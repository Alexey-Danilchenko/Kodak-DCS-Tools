# Building dcrdcpwb

```sh
cmake -S . -B build
cmake --build build --config Release --parallel
```

The binary is copied to `../bin/<platform>` (`Darwin`, `Windows`, or `Linux`).
