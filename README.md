# peggle-pad

Kontrollerstøtte for Peggle Deluxe (og senere Peggle Nights) på PC, slik den var på Xbox 360.
Det er en `ddraw.dll` som legges ved siden av `Peggle.exe`. Spillfilene endres ikke.

## Status

- **Nivå 1, spilling:** prototype, ikke testet ennå.
- **Nivå 2, menynavigasjon** fra knapp til knapp: ikke startet.
- **Nivå 3, Xbox-utseende** med knappeikoner og uten peker: ikke startet.

## Kontroller (nivå 1)

| Knapp | Gjør |
|---|---|
| Høyre eller venstre stikk | Sikter kanonen dit stikken peker. Slipper du, blir siktet stående. |
| LT / RT | Fin-sikting mot venstre / høyre |
| A | Skyt / klikk |
| RB (hold inne) | Raskere tid |
| B / Start | Escape (tilbake / pause) |
| Back + venstre stikk | Fri peker i menyer (til nivå 2 er ferdig) |

## Installere

1. Bruk den ferdige `dist/ddraw.dll`, eller bygg selv med `make` (krever `mingw-w64`), som gir `build/ddraw.dll`.
2. Kopier `ddraw.dll` til spillmappen, ved siden av `Peggle.exe`.
3. **Windows:** Start spillet som vanlig.
4. **Steam-boksen (Proton):** Sett startvalget i Steam til
   `WINEDLLOVERRIDES="ddraw=n,b" %command%`
5. Første gang spillet starter, lages `peggle-pad.ini` i spillmappen.
   Treffer ikke siktet kanonen, juster `CannonX` og `CannonY` der.

Fjern `ddraw.dll` for å gå tilbake til originalen.

## Slik virker det

Peggle sikter kanonen mot musepekeren. DLL-en leser kontrolleren via XInput, regner ut et
punkt på en sirkel rundt kanonen i retningen stikken peker, og sender musemeldinger dit til
spillvinduet. Siktet blir dermed absolutt, ikke en peker du må dra rundt.

Notater fra analysen av Peggle Deluxe (Steam):
- `Peggle.exe` er et PopCap-DRM-skall. Selve spillet ligger som en PE-fil i overlay-dataene
  (offset `0x1c5000 + 0x1a2`). Det er ingen SteamStub.
- Spillet laster `ddraw.dll` dynamisk (`DirectDrawCreate`, `DirectDrawCreateEx`), og derfor
  bruker vi den som inngang.
- Kanonkoden ligger i `Gun.cpp`, rundt `0x477c00–0x484300` i den indre exe-en. Vinkelen regnes
  ut med `_CIatan2` (`0x59e56a`).
