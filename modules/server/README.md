# server

`osal.server`: the surfaces of one program, by the rules of [opensal](https://github.com/openlifa/opensal), each upon a display that
is asked for. `osal.stage` is what it asks: any side of openhal's conversation about displays.

```cpp
osal::serve(connection, osal::provided(), {.confined = "devbox"});   // until one of the two is gone
```

With an `osal::Showing` in its manner a program goes to other displays while it runs, or to none ([using it](../../docs/using.md)).

| File | What |
|---|---|
| `server.cppm` | the conversation with the program, and with the displays |
| `stage.cppm` | where displays come from |
| `acts.cppm` | what a person pressed, and for how long that counts |
| `signs.cppm` | what osal draws itself: the name upon a whole screen, the button that pastes |
