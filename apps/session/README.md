# osal-session

What happened to a program's windows, kept in a file, and said to the program again on any machine: no display, and nobody at it.

```
osal-session record <file> -- <program> [words...]
osal-session play <file> [--seen <directory>] [--pace <times>] -- <program> [words...]
```

It starts the program with itself as the provider of windows (`OPENSAL`), and the provider there was behind it. `record` ends with the
program's status; `play` too, or with 4 where the program does something else than it did. [Using it](../../docs/using.md).
