# Nesso N1

App Android per l'Arduino Nesso N1 con la "Nesso N1 Suite" (firmware 1.5.0 o successivo, repo Companion-Robot).
Parla col Nesso via Bluetooth LE:

- **Nesso**: batteria, ora, pagina; sincronizza l'ora, trova il Nesso, cambia pagina, timeout schermo, TV via IR, rotazione
- **Wi-Fi**: il Nesso cerca le reti, salvi la password, prova la connessione, ora da internet (NTP)
- **Meteo**: posizione e meteo del telefono (Open-Meteo, senza chiave) sulla pagina METEO; chiave OpenWeatherMap facoltativa
- **Companion**: la faccia resta viva senza PC, frasi nella nuvoletta, umore, animazioni meteo

Con un firmware più vecchio funziona solo la configurazione Wi-Fi.

Build: `gradlew assembleDebug` (JDK 17+, Android SDK 35).
