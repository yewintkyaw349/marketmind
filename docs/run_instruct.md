# Running MarketMind

Run every command from the project folder (the one with `Makefile`),
because the programs look for `database/` and `web/` there.

## Windows (ready-made programs)

The `.exe` files in this folder are self-contained: no DLLs or installs needed.

| Program | What it is |
|---|---|
| `marketmind_tui.exe` | Terminal app (sales, inventory, finance, simulation, history) |
| `marketmind_server.exe` | Website at http://localhost:8000 |
| `marketmind.exe` | Small database check |

Double-click or run them from a terminal opened in this folder.
Windows Terminal looks best (UTF-8 box lines and colours).

## Build it yourself

Linux / macOS / MSYS2 (UCRT64) on Windows, with SQLite and libsodium installed:

```
make          # builds all three programs
make test     # automatic sales / refund / CSV / pricing checks
make run-tui  # terminal app
make server   # website
```

MSYS2 packages: `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-libsodium make`

## Open the website on your phone

1. Start `marketmind_server.exe`.
2. It prints a `Phone:` address, for example `http://192.168.1.23:8000`.
3. Connect the phone to the **same Wi-Fi** and open that address.
4. On Windows, click **Allow access** if the firewall asks (Private networks).

The terminal app and the website share the same database, so a sale made
in one shows up in the other.

## CSV export

- Website: Sales page → "Sales CSV" or "Products CSV" (also on the Overview).
- Terminal: Sales tab → Export. Files go to the `exports/` folder.
