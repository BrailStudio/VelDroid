#include "keymap_controller.hpp"

#include "desktop_paths.hpp"

#include <QDir>
#include <QStringList>

#include <string>

namespace {

/// The profile the page edits until a launch flow can name the running game.
constexpr const char* kPracticeGameId = "com.veldroid.practice";
constexpr const char* kProfileName = "default";

QString path_to_qstring(const std::filesystem::path& path) {
#if defined(_WIN32)
    return QDir::toNativeSeparators(QString::fromStdWString(path.wstring()));
#else
    return QString::fromStdString(path.string());
#endif
}

QString binding_of(const veldroid::gaming::Control& control, const char* role) {
    const auto found = control.bindings.find(role);
    if (found == control.bindings.end()) {
        return {};
    }
    return QString::fromStdString(found->second);
}

QString key_summary(const veldroid::gaming::Control& control) {
    QStringList keys;
    for (const auto& binding : control.bindings) {
        keys.append(QString::fromStdString(binding.second));
    }
    return keys.join(QStringLiteral(" "));
}

} // namespace

KeymapController::KeymapController(QObject* parent)
    : QObject(parent),
      game_id_(QString::fromLatin1(kPracticeGameId)),
      profile_name_(QString::fromLatin1(kProfileName)) {
    const QDir root(veldroid::desktop::app_data_root());
    const QString directory = root.filePath(QStringLiteral("Keymaps"));

    std::string error;
    store_ = veldroid::gaming::KeymapStore::open(
        veldroid::desktop::to_filesystem_path(directory), error);

    if (!store_) {
        available_ = false;
        unavailable_reason_ = QString::fromStdString(error);
        editor_ = std::make_unique<veldroid::gaming::KeymapEditor>(
            veldroid::gaming::default_fps_layout(game_id_.toStdString()));
        status_ = QStringLiteral("Editing is disabled: the keymap store could not be opened: ") +
                  unavailable_reason_;
        sync();
        return;
    }

    storage_path_ = path_to_qstring(
        store_->path_for(game_id_.toStdString(), profile_name_.toStdString()));
    load_profile();
    sync();
}

QVariantList KeymapController::controls() const {
    return controls_;
}

QVariantMap KeymapController::selectedControl() const {
    return selected_control_;
}

QString KeymapController::selectedId() const {
    if (!editor_ || !editor_->selected_id().has_value()) {
        return {};
    }
    return QString::fromStdString(*editor_->selected_id());
}

QString KeymapController::gameId() const {
    return game_id_;
}

QString KeymapController::profileName() const {
    return profile_name_;
}

QString KeymapController::storagePath() const {
    return storage_path_;
}

bool KeymapController::storedProfileExists() const {
    return stored_profile_exists_;
}

bool KeymapController::dirty() const {
    return editor_ && editor_->dirty();
}

bool KeymapController::canUndo() const {
    return editor_ && editor_->can_undo();
}

bool KeymapController::canRedo() const {
    return editor_ && editor_->can_redo();
}

bool KeymapController::available() const {
    return available_;
}

QString KeymapController::unavailableReason() const {
    return unavailable_reason_;
}

QString KeymapController::status() const {
    return status_;
}

QVariantList KeymapController::findings() const {
    return findings_;
}

bool KeymapController::hasErrors() const {
    return has_errors_;
}

bool KeymapController::shootingModeEnabled() const {
    return editor_ && editor_->profile().shooting_mode.enabled;
}

QString KeymapController::shootingActivationKey() const {
    if (!editor_) {
        return {};
    }
    return QString::fromStdString(editor_->profile().shooting_mode.activation_key);
}

QString KeymapController::shootingReleaseKey() const {
    if (!editor_) {
        return {};
    }
    return QString::fromStdString(editor_->profile().shooting_mode.release_key);
}

void KeymapController::addControl(const QString& type) {
    if (!available_ || !editor_) {
        set_status(QStringLiteral("Editing is disabled: ") + unavailable_reason_);
        return;
    }

    const auto parsed = veldroid::gaming::control_type_from_string(type.toStdString());
    if (!parsed) {
        set_status(QStringLiteral("Unknown control type: ") + type);
        return;
    }

    const auto change = editor_->add_control(*parsed);
    apply(change);
    if (change.applied) {
        set_status(QStringLiteral("Added a ") + type_label(*parsed) + QStringLiteral(". Save to keep it."));
    }
}

void KeymapController::selectControl(const QString& id) {
    if (!editor_) {
        return;
    }
    if (editor_->selected_id().has_value() && *editor_->selected_id() == id.toStdString()) {
        return;
    }
    editor_->select(id.toStdString());
    sync();
}

void KeymapController::moveControl(const QString& id, double x, double y) {
    if (!available_ || !editor_) {
        return;
    }
    apply(editor_->move_control(id.toStdString(),
                                veldroid::gaming::NormalizedPoint{x, y}));
}

void KeymapController::resizeControl(const QString& id, double width, double height) {
    if (!available_ || !editor_) {
        return;
    }
    apply(editor_->resize_control(id.toStdString(),
                                  veldroid::gaming::NormalizedPoint{width, height}));
}

void KeymapController::assignKey(const QString& role, const QString& key) {
    if (!available_ || !editor_) {
        set_status(QStringLiteral("Editing is disabled: ") + unavailable_reason_);
        return;
    }
    if (!editor_->selected_id().has_value()) {
        set_status(QStringLiteral("Select a control before assigning a key."));
        return;
    }
    apply(editor_->assign_key(*editor_->selected_id(), role.toStdString(), key.toStdString()));
}

void KeymapController::deleteSelected() {
    if (!available_ || !editor_) {
        return;
    }
    const auto change = editor_->delete_selected();
    apply(change);
    if (change.applied) {
        set_status(QStringLiteral("Removed the selected control. Save to keep it."));
    }
}

void KeymapController::setShootingMode(bool enabled) {
    if (!available_ || !editor_) {
        set_status(QStringLiteral("Editing is disabled: ") + unavailable_reason_);
        return;
    }
    auto mode = editor_->profile().shooting_mode;
    mode.enabled = enabled;
    const auto change = editor_->set_shooting_mode(mode);
    apply(change);
    if (change.applied) {
        set_status(enabled ? QStringLiteral("Shooting mode enabled. Save to keep it.")
                           : QStringLiteral("Shooting mode disabled. Save to keep it."));
    }
}

void KeymapController::undo() {
    if (!editor_) {
        return;
    }
    apply(editor_->undo());
}

void KeymapController::redo() {
    if (!editor_) {
        return;
    }
    apply(editor_->redo());
}

void KeymapController::resetToDefault() {
    if (!available_ || !editor_) {
        set_status(QStringLiteral("Editing is disabled: ") + unavailable_reason_);
        return;
    }
    const auto change = editor_->reset_to_defaults(game_id_.toStdString());
    apply(change);
    if (change.applied) {
        set_status(QStringLiteral("Restored the shipped layout. Save to keep it."));
    }
}

void KeymapController::save() {
    if (!available_ || !store_ || !editor_) {
        set_status(QStringLiteral("Cannot save: ") + unavailable_reason_);
        return;
    }

    const auto report = editor_->validation();
    if (!report.ok()) {
        set_status(QStringLiteral("Not saved: ") + first_error(report));
        return;
    }

    std::string error;
    if (!store_->save(editor_->profile(), error)) {
        set_status(QStringLiteral("Not saved: ") + QString::fromStdString(error));
        return;
    }

    editor_->mark_saved();
    stored_profile_exists_ = true;
    sync();
    set_status(QStringLiteral("Saved to ") + storage_path_);
}

void KeymapController::load_profile() {
    const auto loaded = store_->load(game_id_.toStdString(), profile_name_.toStdString());
    switch (loaded.status) {
    case veldroid::gaming::KeymapLoadStatus::Loaded:
        editor_ = std::make_unique<veldroid::gaming::KeymapEditor>(*loaded.profile);
        stored_profile_exists_ = true;
        status_ = QStringLiteral("Loaded the saved profile.");
        break;
    case veldroid::gaming::KeymapLoadStatus::NotFound:
        editor_ = std::make_unique<veldroid::gaming::KeymapEditor>(
            veldroid::gaming::default_fps_layout(game_id_.toStdString()));
        status_ = QStringLiteral("New practice profile from the shipped layout. Save to create the file.");
        break;
    case veldroid::gaming::KeymapLoadStatus::Invalid:
        available_ = false;
        unavailable_reason_ =
            QStringLiteral("the saved profile is invalid and was left untouched: ") +
            QString::fromStdString(loaded.error);
        status_ = QStringLiteral("Editing is disabled: ") + unavailable_reason_;
        editor_ = std::make_unique<veldroid::gaming::KeymapEditor>(
            veldroid::gaming::default_fps_layout(game_id_.toStdString()));
        break;
    case veldroid::gaming::KeymapLoadStatus::NewerSchema:
        available_ = false;
        unavailable_reason_ = QStringLiteral(
            "the saved profile was written by a newer VelDroid and was left untouched");
        status_ = QStringLiteral("Editing is disabled: ") + unavailable_reason_ + QStringLiteral(".");
        editor_ = std::make_unique<veldroid::gaming::KeymapEditor>(
            veldroid::gaming::default_fps_layout(game_id_.toStdString()));
        break;
    }
}

void KeymapController::sync() {
    controls_.clear();
    selected_control_.clear();
    findings_.clear();

    if (editor_) {
        const auto selected = editor_->selected_id();

        for (const auto& control : editor_->profile().controls) {
            QVariantMap row;
            row.insert(QStringLiteral("id"), QString::fromStdString(control.id));
            row.insert(QStringLiteral("type"),
                       QString::fromStdString(veldroid::gaming::to_string(control.type)));
            row.insert(QStringLiteral("typeLabel"), type_label(control.type));
            row.insert(QStringLiteral("x"), control.position.x);
            row.insert(QStringLiteral("y"), control.position.y);
            row.insert(QStringLiteral("w"), control.size.x);
            row.insert(QStringLiteral("h"), control.size.y);
            row.insert(QStringLiteral("keySummary"), key_summary(control));
            row.insert(QStringLiteral("selected"),
                       selected.has_value() && *selected == control.id);
            controls_.append(row);
        }

        if (const auto control = editor_->selected_control()) {
            selected_control_.insert(QStringLiteral("id"),
                                     QString::fromStdString(control->id));
            selected_control_.insert(QStringLiteral("typeLabel"), type_label(control->type));
            selected_control_.insert(
                QStringLiteral("type"),
                QString::fromStdString(veldroid::gaming::to_string(control->type)));
            selected_control_.insert(QStringLiteral("w"), control->size.x);
            selected_control_.insert(QStringLiteral("h"), control->size.y);
            selected_control_.insert(QStringLiteral("primary"), binding_of(*control, "primary"));
            selected_control_.insert(QStringLiteral("secondary"),
                                     binding_of(*control, "secondary"));
            selected_control_.insert(QStringLiteral("up"), binding_of(*control, "up"));
            selected_control_.insert(QStringLiteral("down"), binding_of(*control, "down"));
            selected_control_.insert(QStringLiteral("left"), binding_of(*control, "left"));
            selected_control_.insert(QStringLiteral("right"), binding_of(*control, "right"));
        }

        const auto report = editor_->validation();
        for (const auto& issue : report.issues()) {
            QVariantMap finding;
            finding.insert(QStringLiteral("text"), QString::fromStdString(issue.message));
            finding.insert(QStringLiteral("severity"),
                           issue.severity == veldroid::core::Severity::Error
                               ? QStringLiteral("error")
                               : QStringLiteral("warning"));
            findings_.append(finding);
        }
        has_errors_ = !report.ok();
    }

    emit controlsChanged();
    emit selectionChanged();
    emit dirtyChanged();
    emit historyChanged();
    emit findingsChanged();
    emit stateChanged();
}

void KeymapController::apply(const veldroid::gaming::EditorChange& change) {
    if (change.applied) {
        sync();
        return;
    }

    QString reason = first_error(change.report);
    if (reason.isEmpty() && !change.conflicts.empty()) {
        reason = QString::fromStdString(change.conflicts.front());
    }
    if (reason.isEmpty()) {
        reason = QStringLiteral("The edit was rejected.");
    }
    set_status(reason);
}

void KeymapController::set_status(const QString& text) {
    if (status_ == text) {
        return;
    }
    status_ = text;
    emit statusChanged();
}

QString KeymapController::first_error(const veldroid::core::ValidationReport& report) {
    for (const auto& issue : report.issues()) {
        if (issue.severity == veldroid::core::Severity::Error) {
            return QString::fromStdString(issue.message);
        }
    }
    return {};
}

QString KeymapController::type_label(veldroid::gaming::ControlType type) {
    using veldroid::gaming::ControlType;
    switch (type) {
    case ControlType::Tap:
        return QStringLiteral("Tap");
    case ControlType::Dpad:
        return QStringLiteral("D-pad");
    case ControlType::Joystick:
        return QStringLiteral("Joystick");
    case ControlType::Swipe:
        return QStringLiteral("Swipe");
    case ControlType::RepeatedTap:
        return QStringLiteral("Repeated tap");
    case ControlType::Aim:
        return QStringLiteral("Aim");
    case ControlType::Fire:
        return QStringLiteral("Fire");
    case ControlType::Zoom:
        return QStringLiteral("Zoom");
    case ControlType::Tilt:
        return QStringLiteral("Tilt");
    case ControlType::Combo:
        return QStringLiteral("Combo");
    case ControlType::Macro:
        return QStringLiteral("Macro");
    case ControlType::Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("Control");
}
