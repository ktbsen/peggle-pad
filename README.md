# peggle-pad

Kontrollerstøtte for Peggle Deluxe (og senere Peggle Nights) på PC, slik den var på Xbox 360.
Det er en `wsock32.dll` som legges ved siden av `Peggle.exe`. Spillfilene endres ikke.

## Status

- **Nivå 1, spilling:** virker på Windows (testet i fullskjerm på Peggle Deluxe, Steam). Ikke testet på Steam-boksen ennå.
- **Nivå 2, menynavigasjon** fra knapp til knapp: virker i hovedmenyen, dialoger og pausemenyen. Ikke alle skjermer er gått gjennom.
- **Kontroller-UI i selve bildet:** en myk, glødende ramme som glir til knappen du velger, og knappehint med
  Xbox-symboler og norske ord nederst til venstre (i sidefeltet på brede skjermer, ellers smått inne i bildet).
  I et brett blekner hintene etter 4 sekunder uten input. Uten egen visning (`Presenter=0`) brukes det gamle overlegget.
- **Pekeren skjules** mens kontrolleren er i bruk, og kommer tilbake når musa beveges.
- **Rask lasting:** lasteskjermen tar under ett sekund i stedet for ca. 12.
- **Egen visning (Windows):** rammeløs fullskjerm i skjermens oppløsning, bikubisk oppskalering, og uskarpe,
  nedtonede sider i stedet for svarte striper. Bildet følger skjermens oppfriskning (målt ca. 140 bilder/s på 144 Hz),
  mens spillets egen klokke fortsatt går 100 tikk i sekundet. Det gjelder nå i hver økt (før avhang det av en
  registerverdi spillet lagret fra forrige gang).

## Kontroller

DLL-en ser selv om du er i en meny eller i et brett.

### I menyer

| Knapp | Gjør |
|---|---|
| Styrekors eller venstre stikk | Hopper fra knapp til knapp. På en glidebryter endrer venstre/høyre verdien. |
| A | Velg |
| B | Tilbake (trykker skjermens egen Back/Cancel/Done/OK-knapp) |
| Høyre stikk | Fri peker, for det som ikke er knapper |

### I et brett

Oppsettet følger konsollversjonen (hentet fra spillhjelpen til Peggle 2 på Xbox, som bruker samme oppsett).

| Knapp | Gjør |
|---|---|
| Venstre stikk, venstre/høyre | Dreier kanonen |
| LT eller RT (hold inne) | Sakte, presis dreiing med venstre stikk |
| LB / RB, styrekors venstre/høyre | Dreier i bittesmå steg (hold inne for å gli sakte) |
| A | Skyt / klikk |
| X (hold inne) | Raskere tid |
| Start | Åpner menyen (trykker Menu-knappen) |
| Høyre stikk | Fri peker |

## Installere

1. Bruk den ferdige `dist/wsock32.dll`, eller bygg selv (se under).
2. Kopier `wsock32.dll` til spillmappen, ved siden av `Peggle.exe`.
3. **Windows:** Start spillet som vanlig fra Steam.
4. **Steam-boksen (Proton):** Sett startvalget i Steam til
   `WINEDLLOVERRIDES="wsock32=n,b" %command%`
5. Første gang spillet starter, lages `peggle-pad.ini` i spillmappen. `peggle-pad.log` skrives på nytt ved hver start
   og viser om kontrolleren og spillvinduet ble funnet.

Fjern `wsock32.dll` for å gå tilbake til originalen. Med `Presenter=1` settes spillet i vindusmodus
(`ScreenMode=0` i `HKCU\Software\Steam\Peggle`), og vinduet gjøres rammeløst av DLL-en. Kryss av for Fullscreen i
spillets Options hvis du går tilbake til originalen og vil ha spillets egen fullskjerm.

Innstillinger i `peggle-pad.ini`: `Presenter` (egen visning av/på), `Borderless` (0 = vanlig vindu, med
`WindowWidth`/`WindowHeight`), `VSync`, `LoadSpeed`, `Overlay` (0 = ingen ramme eller hint), `HideCursor`
(0 = pekeren vises alltid), og siktehastighetene.

## Bygge

- Windows: `.\build.ps1` (bruker zig som C-kompilator via en lokal `.venv`), eller `.\build.ps1 -Install` for å
  kopiere rett til spillmappen. Spillet må være lukket.
- Mac/Linux: `make` (krever `mingw-w64`).

Begge gir `build/wsock32.dll`. DLL-en må være 32-bit.

## Slik virker det

`Peggle.exe` er bare et DRM-skall fra PopCap. Det pakker ut det egentlige spillet til
`C:\ProgramData\PopCap Games\Peggle\popcapgame1.exe` og kjører det derfra. En DLL i spillmappen lastes derfor
bare av skallet, ikke av spillet. Skallet importerer `wsock32.dll` (etter ordinalnummer), og den tar Windows fra
spillmappen. Vår `wsock32.dll` sender alle nettverkskall videre til `ws2_32.dll`, og laster så seg selv inn i
spillprosessen (`CreateRemoteThread` + `LoadLibrary`). Der inne gjør den dette (`src/pad.c`, `src/present.c`):

- leser kontrolleren via XInput (alle fire spor, den som sist ble brukt gjelder),
- leser spillets egen liste over knapper fra minnet, og flytter pekeren til midten av knappen som er valgt,
- i et brett: regner ut et punkt på en sirkel rundt kanonen og sender musemeldinger dit. Peggle sikter mot pekeren,
- kjører spillklokka 20 ganger raskere mens lasteskjermen står (lastingen er bundet til klokka, ikke til arbeid),
- tar over spillets siste «vis bildet»-kall (Blt til primærflaten), kopierer det ferdige 800x600-bildet og tegner
  det selv med Direct3D 11 i spillvinduet,
- tegner ramme og knappehint inn i sitt eget bilde (en pikselshader for rammen, en tekstur for hintene som bare
  lages på nytt når innholdet endres; under 0,1 ms per bilde). Uten egen visning brukes et gjennomsiktig vindu.
- skjuler pekeren (`ShowCursor` på spillets tråd) mens kontrolleren er i bruk. Den kan ikke flyttes bort, for
  spillet godtar bare klikk når den ekte pekeren er over vinduet. Rå museinput viser når den ekte musa brukes.

Ingen filer på disk endres. I minnet skrives tre ting: spillklokkas multiplikator under lasting, hvor bildet
ligger i vinduet (for musetreff), og spillets to flagg for bildeventing (`mWaitForVSync` = 1, `mSoftVSyncWait` = 0).
Spillet lagrer selv `WaitForVSync=1` i registeret når det avsluttes. I tillegg endres 24 byte i spillets
kode i minnet, slik at sjekken «er pekeren i vinduet?» bruker hele vinduet og ikke bare 800x600 øverst til venstre
(uten det kunne man ikke skyte i det store vinduet).
`src/wsock32.def` lages av `tools/gen_def.py` fra den ekte `wsock32.dll`, slik at navn og ordinalnumre stemmer.

Notater fra analysen av Peggle Deluxe (Steam):
- Den egentlige spill-exe-en ligger som en PE-fil i overlay-dataene til `Peggle.exe` (offset `0x1c5000 + 0x1a2`).
  Det er ingen SteamStub, men spillet må startes fra Steam.
- I fullskjerm er vinduet like stort som skjermen, og bildet ligger sentrert i 4:3. `Stretch=1` i ini-filen er for
  oppsett der bildet strekkes ut.
- Kanonkoden ligger i `Gun.cpp`, rundt `0x477c00–0x484300` i den indre exe-en. Vinkelen regnes
  ut med `_CIatan2` (`0x59e56a`).
