#pragma once

#include "veldroid/gaming/keymap_editor.hpp"
#include "veldroid/gaming/keymap_store.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

/// Host-side bridge for the visual keymap editor.
///
/// One draft is kept for the practice profile
/// (`<root>/com.veldroid.practice/default.json`). Per-game profiles already
/// exist in `KeymapStore`, but no launch flow tells the shell which game is
/// running yet, so the page edits the practice layout until it can.
///
/// The controller never changes a geometry value itself: every move, resize,
/// key and undo goes through `KeymapEditor`, so its clamping, conflict output
/// and history are the only behaviour the UI has. A profile written by a newer
/// build, or one that cannot be parsed, disables editing and is left untouched.
class KeymapController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList controls READ controls NOTIFY controlsChanged)
    Q_PROPERTY(QVariantMap selectedControl READ selectedControl NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectionChanged)
    Q_PROPERTY(QString gameId READ gameId CONSTANT)
    Q_PROPERTY(QString profileName READ profileName CONSTANT)
    Q_PROPERTY(QString storagePath READ storagePath CONSTANT)
    /// True when a profile file for this draft already exists on disk.
    Q_PROPERTY(bool storedProfileExists READ storedProfileExists NOTIFY stateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    Q_PROPERTY(QString unavailableReason READ unavailableReason NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    /// Validation findings in order. Each entry has `text` and `severity`
    /// ("error" or "warning"); errors are what block a save.
    Q_PROPERTY(QVariantList findings READ findings NOTIFY findingsChanged)
    Q_PROPERTY(bool hasErrors READ hasErrors NOTIFY findingsChanged)
    Q_PROPERTY(bool shootingModeEnabled READ shootingModeEnabled NOTIFY controlsChanged)
    Q_PROPERTY(QString shootingActivationKey READ shootingActivationKey NOTIFY controlsChanged)
    Q_PROPERTY(QString shootingReleaseKey READ shootingReleaseKey NOTIFY controlsChanged)

public:
    explicit KeymapController(QObject* parent = nullptr);

    [[nodiscard]] QVariantList controls() const;
    [[nodiscard]] QVariantMap selectedControl() const;
    [[nodiscard]] QString selectedId() const;
    [[nodiscard]] QString gameId() const;
    [[nodiscard]] QString profileName() const;
    [[nodiscard]] QString storagePath() const;
    [[nodiscard]] bool storedProfileExists() const;
    [[nodiscard]] bool dirty() const;
    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    [[nodiscard]] bool available() const;
    [[nodiscard]] QString unavailableReason() const;
    [[nodiscard]] QString status() const;
    [[nodiscard]] QVariantList findings() const;
    [[nodiscard]] bool hasErrors() const;
    [[nodiscard]] bool shootingModeEnabled() const;
    [[nodiscard]] QString shootingActivationKey() const;
    [[nodiscard]] QString shootingReleaseKey() const;

    /// Adds a control of `type` ("tap", "dpad", "joystick", "swipe", "fire",
    /// "aim", ...) at the centre. The new control becomes selected.
    Q_INVOKABLE void addControl(const QString& type);

    Q_INVOKABLE void selectControl(const QString& id);

    /// Normalized centre. Values outside 0..1 are clamped by the editor.
    Q_INVOKABLE void moveControl(const QString& id, double x, double y);

    /// Normalized size. Values are clamped to 0.01..1 by the editor.
    Q_INVOKABLE void resizeControl(const QString& id, double width, double height);

    /// Assigns `key` to `role` on the selected control. An empty key clears the
    /// role. Roles are "primary", "secondary", "up", "down", "left", "right".
    Q_INVOKABLE void assignKey(const QString& role, const QString& key);

    Q_INVOKABLE void deleteSelected();

    /// Enables or disables aiming with the mouse. Undoable. Does not save.
    Q_INVOKABLE void setShootingMode(bool enabled);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    /// Restores the shipped first-person layout, undoably. Does not save.
    Q_INVOKABLE void resetToDefault();

    /// Validates and writes the draft atomically. Errors block the save.
    Q_INVOKABLE void save();

signals:
    void controlsChanged();
    void selectionChanged();
    void dirtyChanged();
    void historyChanged();
    void stateChanged();
    void statusChanged();
    void findingsChanged();

private:
    void load_profile();
    void sync();
    void apply(const veldroid::gaming::EditorChange& change);
    void set_status(const QString& text);
    [[nodiscard]] static QString first_error(const veldroid::core::ValidationReport& report);
    [[nodiscard]] static QString type_label(veldroid::gaming::ControlType type);

    std::unique_ptr<veldroid::gaming::KeymapStore> store_;
    std::unique_ptr<veldroid::gaming::KeymapEditor> editor_;
    QString game_id_;
    QString profile_name_;
    QString storage_path_;
    QString unavailable_reason_;
    QString status_;
    QVariantList controls_;
    QVariantMap selected_control_;
    QVariantList findings_;
    bool has_errors_ = false;
    bool available_ = true;
    bool stored_profile_exists_ = false;
};
