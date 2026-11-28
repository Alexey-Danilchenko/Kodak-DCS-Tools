# Building dcrprofile

```sh
cmake -S . -B build -DLCMS2_ROOT="$HOME/Development/lcms2-2.20"
cmake --build build --config Release --parallel
```

The binary is copied to `../bin/<platform>` (`Darwin`, `Windows`, or `Linux`).
