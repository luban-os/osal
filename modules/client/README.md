# client

`osal.client`: a program's side of opensal. `Surfaces` is the conversation; `Window` one surface with its two pictures, of which one is
drawn while the other is seen; `content` and `give` are what is pasted and copied. A picture that is not drawn by the processor is shown by the
memory it lies in (`Window::show(memory, offset, stride)`), as [mvulkan](https://github.com/luban-os/mvulkan) does.

[Using it](../../docs/using.md).
