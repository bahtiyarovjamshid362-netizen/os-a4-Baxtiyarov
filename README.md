# Snake (Ilon) o'yini — Operatsion tizimlar 4-topshiriq

- **F.I.Sh:** Baxtiyarov Ixtiyar
- **Guruh:** SRM002-2
- **Mavzu:** Erkin mavzu — C tilida terminal o'yini (Snake), ko'p oqimli (multithreading)

## Qisqa tavsif
Terminalda ishlaydigan klassik "Snake" o'yini. Dastur Operatsion tizimlar
fanidagi quyidagi tushunchalarni amalda qo'llaydi:

| Tushuncha | Dasturda qanday ishlatilgan |
|-----------|-----------------------------|
| Oqimlar (`pthread`) | Kiritish alohida oqimda, o'yin mantig'i asosiy oqimda |
| Mutex | Yo'nalish, ilon va ball umumiy xotirada — `pthread_mutex_t` bilan himoyalangan |
| Fayl tizimi chaqiruvlari | Rekord `highscore.txt` ga `open/read/write/close` orqali saqlanadi |
| `termios` | Terminal "raw" rejimga o'tkaziladi (Enter bosmasdan tugma o'qiladi) |
| Signallar | `SIGINT`/`SIGTERM` ushlanadi, terminal holati tiklanadi |
| `nanosleep` | O'yin tezligini boshqaruvchi taymer |

## Kompilyatsiya va ishga tushirish (Linux / macOS / WSL)
```
make
./snake
```
Yoki: `gcc -Wall -Wextra -O2 -pthread main.c -o snake`

Tozalash: `make clean`

## Boshqaruv
| Tugma | Amal |
|-------|------|
| W A S D yoki strelkalar | Yo'nalish |
| P | Pauza |
| R | Qayta boshlash |
| Q | Chiqish |

Ovqat (`*`) yeng — ilon uzayadi, ball oshadi va o'yin tezlashadi.
Devorga yoki o'ziga urilsangiz o'yin tugaydi.
