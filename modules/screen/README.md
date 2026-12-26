# screen

`osal.screen`: all the surfaces of a program upon the one display there is. It is a `Stage` for `osal.server` that stands upon another, whose
display it takes: a machine's monitor.

- A window has the whole screen; a dialog lies in the middle of its window, a menu where it was asked for.
- What changed is drawn again and nothing else. A window that is alone is shown from its own memory, without a copy.
- Alt+Tab goes from one window to the next.
- Keys write text by the layout of the keyboard, as there is no input method.
- The pointer is drawn from pictures here (`pointers.cppm`) where the provider has none by name.

`as_it_can` uses it where a provider lends no displays, and leaves it out where one does.
