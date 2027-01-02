# osal.record

What a program and whoever shows its windows say to each other (opensal), written into a file as it passes, and said to a program again with
nobody at it.

```cpp
import osal.record;

auto recorder = osal::Recorder::between(program, provider, "slow.session");    // two ends of connections; it lasts as long as they do

const auto session = osal::Session::read("slow.session");
osal::say_again(program, *session, {.given = [](const osal::Given& picture) { /* what it draws this time */ }});
```

The file holds no word of a person's: of every text its length alone. [Using it](../../docs/using.md).
