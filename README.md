# pfetch-fast

> ## ⚠️⚠️⚠️ UWAGA: TO JEST VIBECODED SLOP ⚠️⚠️⚠️
>
> **Ten skrypt został w całości przerobiony przez AI (Claude), a nie napisany ręcznie przez człowieka, który wie co robi.**
> Przetestowany na jednym komputerze, jednej dystrybucji i jednym nastroju.
> Może nie działać, może pokazać głupoty, może się wysypać na Twoim sprzęcie.

Przerobiony [pfetch](https://github.com/dylanaraps/pfetch) pod **Fedorę / Linuksa z rpm**, który odpala się w kilka milisekund zamiast ponad sekundy.

**Żeby to działało szybko, musisz mieć zainstalowane `sqlite3`** (`sudo dnf install sqlite`). Bez tego nie ma różnicy względem oryginału.

## Po co

Oryginalny pfetch liczy pakiety przez `rpm -qa`, a to na typowej Fedorze zajmuje ok. 1 s. Do tego woła `lsb_release` (skrypt w Pythonie), `uname`, `hostname` i `sed`.

Wyniki na jednym komputerze (2623 pakiety), 50 uruchomień:

| wersja | czas na 50 uruchomień | na jedno |
|---|---|---|
| oryginał | ~52,8 s | ~1,05 s |
| pfetch-fast (z `sqlite3`) | ~0,28 s | ~5,5 ms |

## Co zmieniono

- Nazwa dystrybucji, kernel, hostname, uptime i pamięć czytane z `/proc`, `/sys` i `/etc` w samym shellu, bez zewnętrznych procesów.
- Liczba pakietów brana bezpośrednio z bazy rpm przez `sqlite3` (a nie `rpm -qa`). Bez `sqlite3` wraca do `rpm -qa` i jest wolno.
- Ascii i info drukowane w jednym przebiegu, bez ruchów kursora.
- Usunięta obsługa wszystkiego poza Linuksem i logo wszystkiego poza Fedorą.

## Czego tu nie ma

- Wykrywania dystrybucji: logo Fedory jest wpisane na sztywno.
- Obsługi BSD, macOS i reszty.
- Zmiennych `PF_*`, `PF_INFO` i innych opcji konfiguracji.
- Wszystkiego, czego nie sprawdzałem na Twoim sprzęcie.

## Wymagania

- Linux, najlepiej Fedora (lub inna dystrybucja z rpm)
- POSIX `sh`
- **`sqlite3`: obowiązkowo, jeśli chcesz żeby to było szybkie.**

```sh
sudo dnf install sqlite
```

> **Bez `sqlite3` skrypt zadziała, ale wolno**: wraca do `rpm -qa` i jedno uruchomienie trwa ok. 1 s, czyli tyle samo co oryginał. Cały sens tego repo przepada.
> Sprawdź czy masz: `which sqlite3`

## Użycie

```sh
chmod +x pfetch-fast
./pfetch-fast
```

Żeby odpalać z dowolnego miejsca:

```sh
mkdir -p ~/.local/bin
cp pfetch-fast ~/.local/bin/pfetch
```

## Licencja i autorstwo

Bazuje na [pfetch](https://github.com/dylanaraps/pfetch) Dylana Araps, MIT. Zmiany przez Claude (Anthropic) na polecenie użytkownika. Licencja w pliku `LICENSE`.
