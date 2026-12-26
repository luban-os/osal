# AGENTS.md

`luban-os/osal` implements [opensal](https://github.com/openlifa/opensal): a program's windows, upon displays of openhal's
([README.md](README.md), [docs/architecture.md](docs/architecture.md)).

- **Nothing here is any system's.** The kernel is openkal's and the devices are openhal's; no header but Vulkan's, no preprocessor
  branch, no question about which system this is, in any package, tests included. What differs by system is
  [ohal](https://github.com/luban-os/ohal)'s to carry (`tools/lint.sh`, systems).
- **The rules of opensal are in `modules/server`** and in no other package. It knows a `Stage`, and not whose windows they are.
- **Nothing a program says is believed.** A message is read whole or ends the conversation; a memory is measured, and not mapped
  by who serves several programs.
- **It is released as one ok image**: the same file runs on Linux, macOS and Windows, and CI runs it before the windows of each.

## Code, tests, documents

- C++23 modules, `import std;`. A module is one `.cppm`: the exported interface first, then `module :private;`. What can fail returns
  `std::expected`. Types are `PascalCase`, functions and variables `snake_case`, constants `kName`, members end in `_`.
- Tests are mcpplibs.mtest programs; a case names its requirement of `tests/ledgers/` by `clause{"ID"}`. A rule of opensal's is held by
  opensal's own suite, which runs in memory and upon real windows.
- Each package has a `README.md` of at most 50 lines. `docs/` states what is implemented, in declarative sentences.
- Every change is a pull request, in English, without attribution lines. `bash tools/lint.sh` checks what can be checked.
