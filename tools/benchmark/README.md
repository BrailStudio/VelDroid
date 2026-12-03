# Benchmark harness

Standard-library Python tool that validates, stores and compares VelDroid
performance records. See `docs/BENCHMARKING.md` for the schema and the rules.

```powershell
python tools/benchmark/veldroid_bench.py selftest
python tools/benchmark/veldroid_bench.py host
python tools/benchmark/veldroid_bench.py validate run.json
python tools/benchmark/veldroid_bench.py compare baseline.json candidate.json
```

Tests:

```powershell
python -m unittest discover -s tools/benchmark -p "test_*.py" -v
```

This tool validates measurements; it does not create GPU measurements by itself.
