Kellene generálni egy PlatformIO alapú firmware-t erre a panelre.

A cél egy univerzális távirányító készítése mindenféle bluetoothos, Wifis gadgetekhez.

A panel ESP32-S3-WROOM-1U-re épül és a csatolt kapcsolási rajzzal rendelkezik.

A kapcsolási rajzot tárd fel a lábak bekötése végett.

A következő feature-ket kell tudnia:

### Bekapcsológomb 
A bekapcsológombanak úgy kell működnie mint a DJI távirányító. Ha nyomva van akkor 500 ms-enként a LED1-2-3-4 felvillan majd dallammal jelzi a bekapcsolást.
Kikapcsolás ugyanígy, csak visszafelé.

### Akkufesz mérése, LVC
500 ms periódus idővel rá kell mérni az akkufeszre. Ha az alacsonyabb mint egy liion cella minimum feszültsége a kikapcsolási effekt eljátszása után ki kell kapcsolni.
A mért akkufeszt a LED-eken kell kijelezni nyugalmi állapotban.

### Stick kalibráció:
Ha a készülék úgy indul, hogy az FN gomb nyomva van akkor monitorizni kell a stickek értékeit, eltárolni a min, max-ot.
A kalibráció sorrendje vízszintes tengelyen bal - jobb függőleges tengelyen fel - le.
A kalibráció végén az összes stick középállásban lesz majd a felhasználó megnyomja az FN gombot újra. Ekkor kalibrációs dallamot kell lejátszani majd a 4 LED-et egyszerre villantani 5x sikeres kalibráció esetén.
A kalibráció sikeretlen ha az összes AD0-3 tengely nem lett megmozgatva, min-en vagy max-on áll.
A mért analóg értékeket a kalibrációnak megfelelően kell átváltani a feldolgozáshoz.

### Binding (csak BLE módban)
ha a készülék úgy kapcsol be, hogy a landing gomb nyomva van akkor bind módban van. 
Bind módban az összes LED gyorsan villog. 
Ekkor figyelni kell az újonnan megjelenő BLE eszközöket és ha megfelelő MAC címmel kezdődő jelenik meg akkor arra kell csatlakozni, MAC-jét az emulált eepromban el kell menteni, és bekapcsolás után ahhoz automatán csatlakozni ha elérhető. 

### Mód váltás
A Mode switch-el lehet 3 módba kapcsolni:
Cine: BLE HID game controller
Normal: BLE gadgetek kezelése
Sport: nem implementált (majd WIFI később)

#### BLE Gadget kezelés

Ha BLE módban van és a nincs csatlakozott eszköz akkor egy LED-el jobbra balra futófényt kell csinálni.
Ha van csatlakoztatott eszköz akkor akkufeszt kell kijelezni (balról jobbra teljes)

##### Bluetooth-on Shell BLE kisautók vezérlése ezen repó alapján:
https://github.com/martonmiklos/sailfish-ble-rc
Az ilyen "klasszikus vezérlésű" autóknál AD0 a gáz/hátra, AD3 a kormányzás

##### LEGO 42140 vezérlése 
Ezt úgy kell kezelni mint egy tankot: AD0 a bal sebesség, AD2 a jobb keréksor sebessége

#### USB HID gamepad működés
Minden gomb, tengely prezentálása game controllerként USB-n át



Lábkiosztás. A KiCad netlistából (kicad-cli) szedtem ki, az include/pins.h-ban és a fw/README.md táblázatában van. A lényeg:
- Tápellátás: a KEEP_PWR a GPIO38, ez D5-ön át tartja bekapcsolva a DCDC-t. A bekapcsológomb az MCU felé a GPIO18.
- Akku és töltő: az akkufesz mérése a GPIO15 (engedélyezés) és a GPIO8 (ADC), a töltő státuszlábai a GPIO6/7.
- Stickek: AD0 a GPIO4, AD1 a GPIO2, AD2 a GPIO3, AD3 a GPIO5, a zoom görgő a GPIO1.
- Gombok: LAND a GPIO0, FN a 21, CAM a 13, SHOOT a 9. A módkapcsoló a 47/48/45.
- LED-ek, hangszóró: a LED-ek a 46/10/11/12, a buzzer a GPIO17.

Mit tud:
- Be- és kikapcsolás: a gomb nyomva tartása alatt 500 ms-enként gyullad a következő LED (LED1→4), utána szól a dallam és a táp reteszelődik. Ha
  korábban elengeded, a panel kikapcsol. Kikapcsoláskor ugyanez fordítva (LED4→1), lefelé menő dallammal.
- Akkufesz és LVC: 500 ms-enként méri, nyugalmi állapotban 1–4 LED-es sávon mutatja. 3,0 V alatt, 3 egymás utáni mérés után lejátssza a
  kikapcsolási effektet és lekapcsol.
- Kalibráció: ha a bekapcsolás alatt az FN nyomva van, rögzíti a min/max értékeket, a következő FN-nyomásnál pedig a középállást.
  - Sikernél kalibrációs dallam, és mind a 4 LED 5-ször felvillan.
  - Sikertelen, ha valamelyik AD0–AD3 tengely nem mozdult, vagy min/max állásban maradt. Ekkor hibahang szól, és a hibás tengely LED-je villog.
- Bind: csak Normal módban működik. Közben az összes LED gyorsan villog. Az első egyező eszközre csatlakozik, a MAC-jét elmenti az emulált
  EEPROM-ba, és indulás után automatikusan rá csatlakozik.
- Cine mód: BLE HID gamepad.
- Normal mód: csatlakozás nélkül futófény, csatlakozva akkusáv.
  - Shell autók: a sailfish-ble-rc repó alapján a Bburago (SL-…) és a Brandbase (QCAR…) protokoll is benne van. Gáz az AD0, kormányzás az AD3,
    turbó a SHOOT, lámpa a CAM.
  - LEGO 42140: LWP3 protokoll, tankvezérlés: bal oldal az AD0 (A port), jobb oldal az AD2 (B port).
- Sport mód: üres, csak az akkusávot mutatja.
- USB HID gamepad: mindig aktív, 5 tengellyel és 8 gombbal. Mellette van egy CDC interfész is, hogy a feltöltés automatikus reseteléssel menjen.

Amit a kapcsolási rajzból vettem észre, érdemes átnézni:
1. LAND = GPIO0, ez a boot strap láb. Ha bekapcsoláskor már nyomva van, az ESP letöltő módba indul. Ezért a firmware a bekapcsolási animációvégén nézi a LAND és az FN gombot. Bindhez tehát előbb a bekapcsológombot kell megnyomni, és csak utána a LAND-et.
2. A TPS631000 EN lábán nincs lehúzó ellenállás, és D5 miatt a GPIO nem tudja lehúzni. Ha a KEEP_PWR alacsony és a gombot elengeded, az EN lebeghet. Tartalékként a firmware ilyenkor 1 s után deep sleepbe megy, és a bekapcsológomb ébreszti.
3. Akkufesz-osztó: a hardver high-side kapcsolóra módosult (Q3 + Q5 P-FET, R25 gate felhúzó). A firmware csak mérés idejére kapcsolja be az osztót (VBAT_SETTLE_MS várakozás után olvas, majd kikapcsol), így kikapcsolva és két mérés között nem fogyaszt.

Feltételezések, amiket a panelen ellenőrizni kell (include/config.h):
- FN/CAM gombok polaritása: a firmware GND-re húzó gombokat feltételez.
- Tengelyirányok: AXIS_DIR.
- LEGO motorok: a portok és az irányok (a jobb oldal alapból invertálva van).
- Autók MAC-előtagja: nem ismerem, ezért az autókat név alapján azonosítja. A LEGO hubokat a 90:84:2b MAC-előtag alapján. Ha megvannak a valódi előtagok, a src/gadgets.cpp MATCH_RULES táblájába kell beírni őket.
- Táptartás reset közben: szoftveres resetnél (például feltöltés után) a firmware gpio_hold-dal próbálja bekapcsolva tartani a tápot. Nem biztos, hogy az S3-on ez minden resettípusnál működik. Ha nem, feltöltés közben nyomva kell tartani a bekapcsológombot.

Fordítás és feltöltés a fw/ könyvtárban: pio run -t upload. A log a J2 UART-on jön, 115200 baudon.
