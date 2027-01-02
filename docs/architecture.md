# How osal is built

One program that has windows starts one `osal`, or is given a connection to one. When either ends, the other is told, and nothing of a
program outlives it. One that breaks breaks no other's windows.

```
            the program            osal                                          ohal, or another provider
           ┌──────────┐ opensal  ┌───────────────────────────────┐ openhal §6  ┌──────────────────────────┐
           │ client   ├──────────┤ server ── Stage ── screen     ├─────────────┤ windows, or a monitor    │
           └──────────┘          └───────────────────────────────┘             └──────────────────────────┘
            pictures: memory that the program made; its handle goes through, the pixels do not
```

## Why it is divided so

- **`server` holds every rule of opensal, and no other module any.** It knows a `Stage`: a side of openhal's conversation about displays
  that are asked for. Whose windows they are it cannot tell, so it is checked once, in memory, for all systems.
- **`screen` is a `Stage` that stands upon another.** Where a provider lends no displays but has one to be taken --- a machine's monitor
  ---, it lends them itself, and draws them all upon that one. A window has the whole of it. So the server is the same there too.
- **`headless` is a `Stage` in memory**, by ohal's displays of memory, with a person who is a program. Tests use it, and so does who uses
  a program by its windows without a screen: an agent.

- **`record` is between the two, and no rule of either.** What a program says and is told is all that happened to its windows, so a file of
  it is a whole account, and saying it again needs no display. It is a tool's (`osal-session`): what people run has nothing of it. Played, each
  thing is told at its time, after the program has asked for as much as it had then; where it was at rest then, once it is at rest.

## Where a program is seen

The state of its windows is `server`'s, and not the displays'. So a program can change its `Stage` while it runs, or have none
(`Showing`): the next one is raised first, what a person had begun at the last one ends there, and the new one is given the memory, the
windows and what was said of them, and the last picture. What is a place's stays with it: its clipboard, its devices, the acts of a person there.
`Elsewhere.AThousandTimes` does so a thousand times between two places, with a key, a button or a frame on its way; one change
takes less than a millisecond in memory.

## A program on another device

```
  where the program runs                                                          where the person is
 ┌─────────┐ opensal ┌────────┐ openhal §6 ┌──────┐   a stream, opensal §10   ┌───────┐ opensal ┌──────┐
 │ program ├─────────┤ server ├────────────┤ away ├───────────────────────────┤ relay ├─────────┤ osal │ or a desktop
 └─────────┘         └────────┘            └──────┘                           └───────┘         └──────┘
```

- **The state stays where the program is.** `away` is a provider of displays as any, so `server` is the same, and a change of place is `Showing`'s.
- **`relay` is a program as any** to whoever shows windows there: shared memory, handles, and what a confined program is given.
- **What passes is what is other.** `away` keeps the picture that is there. It compares by tiles of 64 by 16 pixels, and finds rows that moved, so that
  what a person scrolls is said and not sent. Each frame is said against the one before it, and the relay shows the newest.
- **No picture waits longer than one picture of the screen.** `pace` lets as many bytes be under way as arrive in the time an answer takes and one
  picture lasts. A program is told `shown`, by which it draws the next, when there is room for that, and not when a person has seen it.
- **Keys are made anew.** A key arrives as what it is and what is printed there. `away` says the layout as far as it has seen it, so that
  `server` finds the same symbol.

`Far.*` holds opensal's whole suite over a stream, compares every pixel of 150 frames of several kinds, and breaks the stream twenty times.
`Speed.WhatIsDrawnIsSeenSoon` prints this, of a window of 1920 by 1080 pixels whose screen shows 120 pictures a second, through a stream that keeps
each byte as long as a network would (i9-13900K; an optimised build; from the program's drawing to the screen there, and pictures a second):

| | 1 Gbit/s, 0.5 ms there and back | 400 Mbit/s, 5 ms | 50 Mbit/s, 30 ms | 20 Mbit/s, 150 ms |
|---|---|---|---|---|
| a line that is typed | 2.2 ms, 120 | 4.9 ms, 120 | 20.5 ms, 120 | 86 ms, 115 |
| text that is scrolled | 9.2 ms, 115 | 10.8 ms, 110 | 30 ms, 71 | 101 ms, 27 |
| photographs scrolled | 11 ms, 93 | 16 ms, 94 | 70 ms, 16 | 194 ms, 9 |

Films and photographs that change need a video's coding, which is not here.

## What a frame costs

A program draws in memory it made, and says which memory. `server` hands its number on; ohal reads it. So no processor copies a
picture in osal. `screen` copies where several surfaces are put together, only what changed; a window that has the screen to itself is
not copied there either.

A key costs two connections: from the displays to osal, and from there to the program. On an i9-13900K with other work (load average 18)
it is there after 22 to 27 us, 99 of 100 within 110 us (`Headless.AKeyIsThereAtOnce`, an optimised build).

## What is believed of a program

Nothing. Each message is read whole or ends the conversation; a picture is within its memory, or is none. The server knows how
long a memory is and does not map it: a program that makes it shorter ends its own windows and no other's. A person's act is a number that
`server` gave out: to which surface, when, and whether it was a paste, is kept here (`acts.cppm`), and a program can only show it.

A program that is confined (`--confined=<name>`) has a border and a title of osal's making. The title begins with the name, which nothing
the program says can push aside. A whole screen shows it for five seconds; Ctrl+Alt+Escape always leaves, and the program does not hear it.
