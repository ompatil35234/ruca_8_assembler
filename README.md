# r8ec

`r8ec` is an assembler for RUCA-8 that creates binaries in accordance with the
RUCA-8-E0 specification. It takes a `.ruca8` file as input, and outputs either
a `r8e0` combined file, which combines the RAM and ROM of the program, two
`.r8e0p` (rom) and `.r8e0m` (ram) files, or raw `.rom.bin` (rom) and `.ram.bin`
(ram) files.


## Building

The included `Makefile` builds the project.
```
make
```

Alternatively, using bash,
```
g++ main.cpp tokenizer.cpp -o r8ec
```

## Usage

```
r8ec SOURCE [-o OUTPUT]... [-FLAGS]...
```

| Flag   | Meaning                                                |
|--------|--------------------------------------------------------|
| `-o`   | combined program output (`.r8e0`)                      |
| `-p`   | split program ROM output (`.r8e0p`)                    |
| `-m`   | split RAM output (`.r8e0m`)                            |
| `-rom` | raw ROM binary (no magic/header)                       |
| `-ram` | raw RAM binary (no magic/header)                       |
| `-q`   | suppress warnings                                      |

The output flags are not mutually exclusive, but mixing file types warns unless
`-q` is passed. If no `SOURCE` is given, input is read from stdin.

Examples:

```
r8ec programs/fibonacci.ruca8 -o fibonacci.r8e0
r8ec programs/fibonacci.ruca8 -p fib.r8e0p -m fib.r8e0m
r8ec programs/fibonacci.ruca8 -rom fib.rom.bin -ram fib.ram.bin
```

This assembler, as demonstrated by `hello_world.ruca8`, is compatible with the C
preprocessor (`cpp`).

## Examples

See `programs/` — includes `add`, `animation`, `bouncing_ball`, `hello_world`
and `write_digits` with their pre-assembled `.r8e0` outputs.

## License

MIT License

Copyright (c) 2026 Om Patil

