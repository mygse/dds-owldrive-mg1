#!/usr/bin/env python3
"""Build the shareable OwlDrive Installer packages. Run it on the system you are building for.

    python installer/build_package.py              -> installer/dist/
        OwlDriveInstaller/             (Windows)  OwlDriveInstaller.exe  + apps/ + README.txt
        OwlDriveInstaller-macos/       (macOS)    OwlDriveInstaller      + apps/ + README.txt     [must be built ON a Mac]
        OwlDriveInstaller-linux/       (Linux)    OwlDriveInstaller      + apps/ + README.txt
        OwlDriveInstaller-source/      (any)      the Python source, launchers for macOS / Linux / Windows, apps/
    Every package holds three app sets: apps/ (English), apps-tr/ (Turkish), apps-ru/ (Russian); the installer takes the one of the
    language its page is shown in. The build stops when a set is missing (python build/stage_owl.py --lang all makes the two).
    python installer/build_package.py --source-only    only the last one (needs nothing but Python)

The one-file program holds the page, the installer core and Python itself, so the user installs nothing. PyInstaller
cannot build for another system, so the macOS program comes from a Mac (or from the GitHub workflow in
installer/github-workflow-installer.yml, which builds and tests all three). The source package runs everywhere.
On this PC use installer/.venv (pinned to the library versions that worked on the car):
    installer/.venv/Scripts/python.exe installer/build_package.py
Every package gets README.txt, README-TR.txt and README-RU.txt. The page texts live in installer/lang/*.json; the build stops when
index.html was not refreshed from them (installer/lang_embed.py).
"""
import os
import shutil
import stat
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
CORE = os.path.join(ROOT, "build", "deploy")
if not os.path.isfile(os.path.join(CORE, "car_install.py")):
    CORE = HERE                      # the published layout: everything lies beside this file
sys.path.insert(0, CORE)
import car_install as ci   # noqa: E402

DIST = os.path.join(HERE, "dist")
PINS = '"paramiko==2.8.1" "cryptography==41.0.2" six'
SYSTEM = "windows" if os.name == "nt" else "macos" if sys.platform == "darwin" else "linux"

README = """OwlDrive Installer - DDS Performance (ddsperf.com)
==================================================
Installs the OwlDrive apps on a BMW NBT Evo (iDrive 5 / 6) head unit over the ENET cable.
What works where
  - Proven on: BMW G30 with NBT Evo (iDrive 6), Bosch MG1CS201 engine unit (B58 six-cylinder), ZF 8HP, xDrive.
  - Launch Owl, Health Owl and the installer do not depend on the engine. Health Owl finds out which control units
    your car has on its first scan (that scan takes a few minutes).
  - Tuning / Sport / Track / Engine Owl read the engine unit with requests taken from that one engine software.
    On another engine unit the full-screen apps show "ENGINE UNIT NOT VERIFIED": values may be missing or wrong.
    Tuning Owl's "DID probe" page shows what your engine unit answers - please send us a photo of it.
  - xDrive Owl needs all-wheel drive and the 8-speed automatic. Exhaust Owl needs the factory exhaust flap.
  - Fault descriptions in Health Owl are not included (they are BMW's texts); without them it shows the codes.

Before you start
  1. Park the car and wake iDrive. Plug the ENET cable into the OBD port and into this computer.
  2. Enable SSH on the head unit with the Bavarian SSH Client (https://ssh.bavarian-aa.uk/).
     SSH locks again every time the head unit restarts.

Start
%(start)s

Use
  1. A page opens in your browser. Keep the small text window open; closing it stops the installer.
  2. On the page: Check the car. Step 2 then lists every app that is on the head unit, from this installer or
     any other, and you choose Keep or Remove for each. In step 3 tick the OwlDrive apps you want. Step 4 shows
     exactly what will be installed, replaced, removed and kept; nothing changes until you confirm it.
  3. Restart iDrive (hold the volume knob until the screen goes dark). The apps are under My Vehicle.

Good to know
  - The check only reads. It compares the head unit's framework with the one these apps were built for and
    refuses to install on a head unit that does not match.
  - Every file is read back and compared after it is sent.
  - Apps from other installers are never touched unless you choose Remove for them. Before such an app is
    removed, or replaced by an OwlDrive app of the same name, a copy is downloaded into the "backups" folder next to
    this program and checked. Step 5 on the page lists these copies; Restore puts one back exactly as it was
    saved (its folder name and its menu slot must be free on the head unit).
  - Two apps that use the same menu slot cannot both load. The page shows every app's slot, tells you which two
    clash, and will not install until that is solved. To keep both, give the OwlDrive app another slot in step 3
    (or press "Use the next free slot for our app"); the installer writes that number into the app as it sends it.
  - To look at the page without a car, start it with --demo (see Start).
  - The page talks only to this computer and to the head unit. Nothing is sent to the internet.
  - The apps come in English, Turkish and Russian. The installer installs the language its page is shown in (switch at
    the top right); step 4 names it. There is no language setting inside the apps. To change the language later,
    switch the page and install the apps again.
%(notes)s
If the apps show "Our apps are paused": iDrive restarted three times within a minute each. Press Resume, or let iDrive run for
more than a minute, or press End the pause in step 2 of the page. Install all OwlDrive apps of this package together.

Apps that can send a command to the car (only when you press their button): Health Owl (clearing faults, only standing in Park),
xDrive Owl and Exhaust Owl.
Everything else only reads.
"""
START = {
    "windows": "  Double-click OwlDriveInstaller.exe.   Demo without a car: open a command prompt here and run  OwlDriveInstaller.exe --demo",
    "macos": "  The first time: right-click OwlDriveInstaller, choose Open, then Open again (the program is not signed with an\n"
             "  Apple developer certificate, so a plain double-click is refused once).\n"
             "  Demo without a car: in Terminal, in this folder, run  ./OwlDriveInstaller --demo",
    "linux": "  In a terminal, in this folder, run  ./OwlDriveInstaller      Demo without a car:  ./OwlDriveInstaller --demo",
    "source": "  You need Python 3.9 or newer (https://www.python.org/downloads/).\n"
              "  macOS:    double-click  OwlDrive Installer.command   (first time: right-click, Open)\n"
              "  Linux:    in a terminal run  sh owldrive-installer.sh\n"
              "  Windows:  in a command prompt run  py -m pip install " + PINS.replace('"', '') + "  once, then  py deck_installer.py\n"
              "  The macOS and Linux launchers set up their own small Python environment in this folder the first time\n"
              "  (that step needs the internet once). Demo without a car: add  --demo  to the command.",
}
NOTES = {
    "windows": "  - Some virus scanners are suspicious of self-contained programs like this one, and Windows may show\n"
               "    \"Windows protected your PC\" the first time (More info -> Run anyway). The source package avoids both.\n",
    "macos": "  - macOS asks once for permission to find devices on your local network. Allow it, or the head unit\n"
             "    cannot be reached.\n",
    "linux": "",
    "source": "  - macOS asks once for permission to find devices on your local network. Allow it.\n",
}
LAUNCHER = """#!/bin/sh
# OwlDrive Installer - DDS Performance. Starts the installer from its Python source (macOS / Linux).
cd "$(dirname "$0")" || exit 1
PY=python3
command -v "$PY" >/dev/null 2>&1 || { echo "Python 3 is needed: https://www.python.org/downloads/"; printf "Press Enter to close. "; read _; exit 1; }
if [ ! -x .venv/bin/python ]; then
  echo "First start: setting up (needs the internet once)..."
  "$PY" -m venv .venv && .venv/bin/python -m pip install -q %s || { echo "Setup failed."; printf "Press Enter to close. "; read _; exit 1; }
fi
exec .venv/bin/python deck_installer.py "$@"
""" % PINS


# ---- the same README in Turkish and Russian (README-TR.txt, README-RU.txt). Keep them in step with README, START and NOTES above; the quoted
# button names are the ones of the page (lang/tr.json, lang/ru.json).
README_LANG = {"tr": """OwlDrive Installer - DDS Performance (ddsperf.com)
==================================================
OwlDrive uygulamalarını ENET kablosu üzerinden bir BMW NBT Evo'ya (iDrive 5 / 6) yükler.
Nerede ne çalışır
  - Çalıştığı kanıtlanan araç: NBT Evo'lu (iDrive 6) BMW G30, Bosch MG1CS201 motor kontrol ünitesi (altı silindirli B58),
    ZF 8HP, xDrive.
  - Launch Owl, Health Owl ve yükleyici motora bağlı değildir. Health Owl, aracınızda hangi kontrol ünitelerinin bulunduğunu
    ilk taramasında belirler (bu tarama birkaç dakika sürer).
  - Tuning / Sport / Track / Engine Owl, motor kontrol ünitesini yalnızca o tek motor yazılımından alınan sorgularla okur.
    Başka bir motor kontrol ünitesinde tam ekran uygulamalar "ENGINE UNIT NOT VERIFIED" (motor ünitesi doğrulanmadı) yazar:
    değerler eksik veya yanlış olabilir. Tuning Owl'un "DID probe" sayfası, motor kontrol ünitenizin neye yanıt verdiğini
    gösterir - lütfen bize bu sayfanın fotoğrafını gönderin.
%(light)s  - xDrive Owl için dört tekerlekten çekiş ve 8 ileri otomatik şanzıman gerekir. Exhaust Owl için fabrika çıkışlı egzoz klapesi
    gerekir.
  - Health Owl'daki arıza açıklamaları pakete dahil değildir (bunlar BMW'nin metinleridir); onlar olmadan yalnızca kodları gösterir.

Başlamadan önce
  1. Aracı park edin ve iDrive'ı uyandırın. ENET kablosunu OBD soketine ve bu bilgisayara takın.
  2. Bavarian SSH Client ile (https://ssh.bavarian-aa.uk/) NBT'de SSH'yi açın.
     SSH, NBT her yeniden başladığında tekrar kilitlenir.

Başlatma
%(start)s

Kullanım
  1. Tarayıcınızda bir sayfa açılır. Küçük metin penceresini açık tutun; kapatırsanız yükleyici durur.
  2. Sayfada: "Aracı kontrol et". Ardından 2. adım, bu yükleyiciden veya başkasından, NBT'deki tüm uygulamaları listeler;
     her biri için "Kalsın" veya "Kaldır" seçersiniz. 3. adımda istediğiniz OwlDrive uygulamalarını işaretleyin. 4. adım tam
     olarak nelerin yükleneceğini, değiştirileceğini, kaldırılacağını ve kalacağını gösterir; siz onaylayana kadar hiçbir şey
     değişmez.
  3. iDrive'ı yeniden başlatın (ekran kararana kadar ses düğmesini basılı tutun). Uygulamalar Aracım menüsündedir.

Bilmenizde fayda var
  - Kontrol yalnızca okuma yapar. NBT'nin framework sürümünü, bu uygulamaların geliştirildiği sürümle karşılaştırır ve
    uyuşmayan bir NBT'ye yükleme yapmayı reddeder.
  - Her dosya gönderildikten sonra geri okunur ve karşılaştırılır.
  - Başka yükleyicilerin uygulamalarına, siz onlar için "Kaldır"ı seçmedikçe asla dokunulmaz. Böyle bir uygulama kaldırılmadan
    veya aynı adlı bir OwlDrive uygulamasıyla değiştirilmeden önce, bu programın yanındaki "backups" klasörüne bir kopyası
    indirilir ve kontrol edilir. Sayfadaki 5. adım bu kopyaları listeler; "Geri yükle", kopyayı tam olarak kaydedildiği haliyle geri
    koyar (klasör adı ve menü adresi NBT'de boş olmalıdır).
  - Aynı menü adresini kullanan iki uygulama birlikte yüklenip açılamaz. Sayfa her uygulamanın adresini gösterir, hangi ikisinin
    çakıştığını söyler ve bu çözülene kadar yükleme yapmaz. İkisini de tutmak için 3. adımda OwlDrive uygulamasına başka bir adres
    verin (veya "Bizim uygulamaya sıradaki boş adresi ver" düğmesine basın); yükleyici bu numarayı uygulamayı gönderirken içine
    yazar.
  - Sayfaya araç olmadan bakmak için programı --demo ile başlatın (Başlatma bölümüne bakın).
  - Sayfa yalnızca bu bilgisayarla ve NBT'yle haberleşir. İnternete hiçbir şey gönderilmez.
  - Uygulamaların Türkçe, İngilizce ve Rusça sürümleri vardır. Yükleyici, sayfası hangi dildeyse o dildekileri yükler (sağ üstten
    değiştirilir); 4. adımda dil yazılıdır. Uygulamaların içinde dil ayarı yoktur. Dili sonradan değiştirmek için sayfanın dilini
    değiştirip uygulamaları yeniden yükleyin.
%(notes)s
Uygulamalar "Uygulamalarımız duraklatıldı" yazıyorsa: iDrive, her seferinde bir dakika dolmadan, üç kez
yeniden başlamıştır. "Şimdi çalıştır" düğmesine basın, iDrive'ı bir dakikadan uzun süre çalışır bırakın veya sayfanın 2. adımında
"Duraklatmayı bitir" düğmesine basın. Bu paketteki tüm OwlDrive uygulamalarını birlikte yükleyin.

Araca komut gönderebilen uygulamalar (yalnızca siz düğmelerine bastığınızda): Health Owl (arıza kayıtlarını silme, yalnızca araç
P konumunda dururken), %(senders)s. Diğerlerinin hepsi yalnızca okuma yapar.
""", "ru": """OwlDrive Installer - DDS Performance (ddsperf.com)
==================================================
Устанавливает приложения OwlDrive на головное устройство BMW NBT Evo (iDrive 5 / 6) по кабелю ENET.
Что и где работает
  - Работа подтверждена на: BMW G30 с NBT Evo (iDrive 6), блок управления двигателем Bosch MG1CS201 (шестицилиндровый B58),
    ZF 8HP, xDrive.
  - Launch Owl, Health Owl и установщик не зависят от двигателя. Какие блоки управления есть в вашем автомобиле, Health Owl
    определяет при первом сканировании (оно занимает несколько минут).
  - Tuning / Sport / Track / Engine Owl читают блок управления двигателем с помощью запросов, взятых из одной конкретной
    прошивки двигателя. С другим блоком управления двигателем полноэкранные приложения показывают "ENGINE UNIT NOT VERIFIED"
    (блок двигателя не проверен): значения могут отсутствовать или быть неверными. Страница "DID probe" в Tuning Owl показывает,
    на что отвечает ваш блок управления двигателем, - пожалуйста, пришлите нам её фотографию.
%(light)s  - Для xDrive Owl нужны полный привод и 8-ступенчатый автомат. Для Exhaust Owl нужна заводская заслонка выпуска.
  - Описания ошибок в Health Owl не входят в комплект (это тексты BMW); без них приложение показывает коды.

Перед началом
  1. Припаркуйте автомобиль и разбудите iDrive. Подключите кабель ENET к разъёму OBD и к этому компьютеру.
  2. Включите SSH на головном устройстве с помощью Bavarian SSH Client (https://ssh.bavarian-aa.uk/).
     SSH снова блокируется при каждом перезапуске головного устройства.

Запуск
%(start)s

Использование
  1. В браузере откроется страница. Не закрывайте маленькое текстовое окно: если его закрыть, установщик остановится.
  2. На странице нажмите «Проверить автомобиль». После этого шаг 2 покажет все приложения на головном устройстве, из этого
     установщика или любого другого, и для каждого вы выбираете «Оставить» или «Удалить». На шаге 3 отметьте нужные приложения
     OwlDrive. Шаг 4 показывает, что именно будет установлено, заменено, удалено и оставлено; ничего не меняется, пока вы это не
     подтвердите.
  3. Перезапустите iDrive (удерживайте регулятор громкости, пока экран не погаснет). Приложения находятся в меню
     «Мой автомобиль».

Полезно знать
  - Проверка только читает данные. Она сравнивает фреймворк головного устройства с тем, для которого созданы эти приложения, и
    отказывается от установки, если головное устройство не подходит.
  - Каждый файл после отправки считывается обратно и сравнивается.
  - Приложения из других установщиков никогда не затрагиваются, если вы не выбрали для них «Удалить». Прежде чем такое приложение
    будет удалено или заменено приложением OwlDrive с тем же именем, его копия загружается в папку "backups" рядом с этой
    программой и проверяется. Шаг 5 на странице показывает эти копии; «Восстановить» возвращает копию точно в том виде, в каком
    она была сохранена (имя её папки и её слот меню должны быть свободны на головном устройстве).
  - Два приложения с одним и тем же слотом меню не могут загрузиться оба. Страница показывает слот каждого приложения, сообщает,
    какие два конфликтуют, и не начнёт установку, пока конфликт не устранён. Чтобы оставить оба, задайте приложению OwlDrive
    другой слот на шаге 3 (или нажмите «Взять следующий свободный слот для нашего приложения»); установщик запишет этот номер в
    приложение при отправке.
  - Чтобы посмотреть страницу без автомобиля, запустите программу с параметром --demo (см. «Запуск»).
  - Страница обменивается данными только с этим компьютером и с головным устройством. В интернет ничего не отправляется.
  - Приложения есть на русском, английском и турецком языках. Установщик ставит приложения на языке своей страницы (переключается
    справа вверху); язык указан на шаге 4. В самих приложениях настройки языка нет. Чтобы сменить язык позже, переключите страницу
    и установите приложения снова.
%(notes)s
Если приложения показывают «Наши приложения на паузе»: iDrive перезапустился три раза, каждый раз в
течение минуты. Нажмите «Запустить», или дайте iDrive поработать больше минуты, или нажмите «Завершить паузу» на шаге 2 страницы.
Устанавливайте все приложения OwlDrive из этого пакета вместе.

Приложения, которые могут отправить команду в автомобиль (только когда вы нажимаете их кнопку): Health Owl (удаление ошибок,
только на стоянке в положении P), %(senders)s. Все остальные только читают данные.
"""}
LIGHT_LANG = {"tr": "", "ru": ""}
START_LANG = {
    "tr": {
        "windows": "  OwlDriveInstaller.exe dosyasına çift tıklayın.   Araç olmadan demo: burada bir komut istemi açıp şunu çalıştırın:\n"
                   "  OwlDriveInstaller.exe --demo",
        "macos": "  İlk seferde: OwlDriveInstaller'a sağ tıklayın, Aç'ı seçin, ardından yeniden Aç'a tıklayın (program bir Apple geliştirici\n"
                 "  sertifikasıyla imzalanmadığı için normal çift tıklama bir kez reddedilir).\n"
                 "  Araç olmadan demo: Terminal'de, bu klasörde şunu çalıştırın:  ./OwlDriveInstaller --demo",
        "linux": "  Terminalde, bu klasörde şunu çalıştırın:  ./OwlDriveInstaller      Araç olmadan demo:  ./OwlDriveInstaller --demo",
        "source": "  Python 3.9 veya daha yeni bir sürüm gerekir (https://www.python.org/downloads/).\n"
                  "  macOS:    OwlDrive Installer.command  dosyasına çift tıklayın   (ilk seferde: sağ tıklayın, Aç)\n"
                  "  Linux:    terminalde şunu çalıştırın:  sh owldrive-installer.sh\n"
                  "  Windows:  komut isteminde bir kez şunu çalıştırın:  py -m pip install " + PINS.replace('"', '') + "\n"
                  "            ardından:  py deck_installer.py\n"
                  "  macOS ve Linux başlatıcıları ilk seferde bu klasörde kendi küçük Python ortamlarını kurar (bu adım için bir kez\n"
                  "  internet gerekir). Araç olmadan demo: komuta  --demo  ekleyin.",
    },
    "ru": {
        "windows": "  Дважды щёлкните OwlDriveInstaller.exe.   Демо без автомобиля: откройте здесь командную строку и выполните\n"
                   "  OwlDriveInstaller.exe --demo",
        "macos": "  В первый раз: щёлкните OwlDriveInstaller правой кнопкой, выберите «Открыть», затем ещё раз «Открыть» (программа не\n"
                 "  подписана сертификатом разработчика Apple, поэтому обычный двойной щелчок один раз будет отклонён).\n"
                 "  Демо без автомобиля: в Терминале, в этой папке, выполните  ./OwlDriveInstaller --demo",
        "linux": "  В терминале, в этой папке, выполните  ./OwlDriveInstaller      Демо без автомобиля:  ./OwlDriveInstaller --demo",
        "source": "  Нужен Python 3.9 или новее (https://www.python.org/downloads/).\n"
                  "  macOS:    дважды щёлкните  OwlDrive Installer.command   (в первый раз: правая кнопка, «Открыть»)\n"
                  "  Linux:    в терминале выполните  sh owldrive-installer.sh\n"
                  "  Windows:  в командной строке один раз выполните  py -m pip install " + PINS.replace('"', '') + "\n"
                  "            затем  py deck_installer.py\n"
                  "  При первом запуске программы запуска для macOS и Linux создают в этой папке собственное небольшое окружение Python\n"
                  "  (для этого шага один раз нужен интернет). Демо без автомобиля: добавьте к команде  --demo .",
    },
}
NOTES_LANG = {
    "tr": {
        "windows": "  - Bazı virüs tarayıcıları bunun gibi tek dosyalık programlardan şüphelenir ve Windows ilk seferde \"Windows kişisel\n"
                   "    bilgisayarınızı korudu\" uyarısını gösterebilir (Ek bilgi -> Yine de çalıştır). Kaynak kod paketinde ikisi de olmaz.\n",
        "macos": "  - macOS bir kez, yerel ağınızdaki aygıtları bulmak için izin ister. İzin verin; aksi halde NBT'ye ulaşılamaz.\n",
        "linux": "",
        "source": "  - macOS bir kez, yerel ağınızdaki aygıtları bulmak için izin ister. İzin verin.\n",
    },
    "ru": {
        "windows": "  - Некоторые антивирусы с подозрением относятся к таким программам из одного файла, а Windows при первом запуске может\n"
                   "    показать «Система Windows защитила ваш компьютер» (Подробнее -> Выполнить в любом случае). С пакетом исходного кода\n"
                   "    не бывает ни того, ни другого.\n",
        "macos": "  - macOS один раз запросит разрешение на поиск устройств в локальной сети. Разрешите, иначе головное устройство будет\n"
                 "    недоступно.\n",
        "linux": "",
        "source": "  - macOS один раз запросит разрешение на поиск устройств в локальной сети. Разрешите.\n",
    },
}


def write_readmes(out, kind):
    """README.txt (English) plus README-TR.txt and README-RU.txt (with a byte order mark, so Windows Notepad shows the letters)."""
    write(os.path.join(out, "README.txt"), README % {"start": START[kind], "notes": NOTES[kind]})
    has = lambda a: os.path.isdir(os.path.join(out, "apps", a))
    names = ["xDrive Owl", "Exhaust Owl"]
    for lang, both in (("tr", " ve "), ("ru", " и ")):
        text = README_LANG[lang] % {"start": START_LANG[lang][kind], "notes": NOTES_LANG[lang][kind], "light": LIGHT_LANG[lang] if has("LightOwlFS") else "",
                                    "senders": ", ".join(names[:-1]) + both + names[-1]}
        write(os.path.join(out, "README-%s.txt" % lang.upper()), "\ufeff" + text)


def check_page():
    """The page carries its texts in three languages; they must be the ones of lang/*.json."""
    if subprocess.run([sys.executable, os.path.join(HERE, "lang_embed.py"), "--check"]).returncode != 0:
        raise SystemExit("STOP: nothing was built. The texts in index.html do not match installer/lang/*.json (see the line above).\n"
                         "Run  python installer/lang_embed.py  and build again.")


def copy_apps(dst, private=False, lang="en"):
    """private=False (shareable packages): the fault-description files (dtc_*.txt = BMW's texts taken from the
    user's own ISTA) are left out; Health Owl then shows codes without descriptions. build/gen_dtc_text.py makes them."""
    src, n = ci.lang_source(os.path.join(HERE, "apps") if CORE == HERE else ci.DEF["source"], lang), 0
    skip = None if private else (lambda d, names: [x for x in names if x.startswith("dtc_") and x.endswith(".txt")])
    for a in sorted(os.listdir(src)):
        if os.path.isdir(os.path.join(src, a)):
            shutil.copytree(os.path.join(src, a), os.path.join(dst, a), ignore=skip)
            n += 1
    if lang != "en":                     # the note that tells the installer which language this set is
        shutil.copy2(os.path.join(src, ci.LANG_FILE), os.path.join(dst, ci.LANG_FILE))
    return n


def check_sets():
    """English, Turkish and Russian set: the same apps, and the files without texts byte for byte the same (one build, one package)."""
    en = os.path.join(HERE, "apps") if CORE == HERE else ci.DEF["source"]
    files = lambda d: sorted(os.path.relpath(os.path.join(dp, f), d).replace(os.sep, "/") for dp, _, fs in os.walk(d) for f in fs if dp != d)
    own = lambda f: f.endswith((".xml", ".zip", "/fsrender")) or os.path.basename(f).startswith("lib")
    for lang in [x for x in ci.LANGS if x != "en"]:
        d, bad = ci.lang_source(en, lang), []
        if not os.path.isdir(d) or ci.source_lang(d) != lang:
            bad.append("the folder is missing or not marked as this language")
        else:
            bad += ["not in both sets: " + f for f in sorted(set(files(d)) ^ set(files(en)))]
            bad += ["differs from the English set: " + f for f in files(en) if not own(f) and f in files(d) and open(os.path.join(d, f), "rb").read() != open(os.path.join(en, f), "rb").read()]
        if bad:
            raise SystemExit("STOP: nothing was built. %s app set (%s):\n  %s\nRun  python build/stage_owl.py  and  python build/stage_owl.py --lang all  first." % (ci.LANGS[lang], d, "\n  ".join(bad[:8])))


def copy_sets(out, private=False):
    """apps/ = English, apps-tr/ and apps-ru/ beside it. Returns the number of apps in one set."""
    n = [copy_apps(ci.lang_source(os.path.join(out, "apps"), lang), private, lang) for lang in ci.LANGS]
    assert len(set(n)) == 1, n
    return n[0]


def write(path, text, executable=False):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    if executable:
        os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def fresh(path):
    if os.path.isdir(path):
        shutil.rmtree(path)
    os.makedirs(path)
    return path


def size_mb(path):
    return sum(os.path.getsize(os.path.join(dp, f)) for dp, _, fs in os.walk(path) for f in fs) / 1e6


def build_source():
    out = fresh(os.path.join(DIST, "OwlDriveInstaller-source"))
    for f in ("deck_installer.py", "index.html", "apps.json"):
        shutil.copy2(os.path.join(HERE, f), out)
    for f in ("car_install.py", "compat_check.py", "versions.json", "framework_profiles.json"):
        shutil.copy2(os.path.join(CORE, f), out)
    n = copy_sets(out)
    write(os.path.join(out, "OwlDrive Installer.command"), LAUNCHER, True)
    write(os.path.join(out, "owldrive-installer.sh"), LAUNCHER, True)
    write_readmes(out, "source")
    print("source package: %s  (%d apps, %.1f MB)" % (out, n, size_mb(out)))


def build_program():
    name = {"windows": "OwlDriveInstaller", "macos": "OwlDriveInstaller-macos", "linux": "OwlDriveInstaller-linux"}[SYSTEM]
    out, work = fresh(os.path.join(DIST, name)), os.path.join(DIST, "_work")
    sep = os.pathsep
    cmd = [sys.executable, "-m", "PyInstaller", "--noconfirm", "--clean", "--onefile", "--console", "--name", "OwlDriveInstaller",
           "--distpath", out, "--workpath", work, "--specpath", work, "--paths", CORE,
           "--add-data", os.path.join(HERE, "index.html") + sep + ".",
           "--add-data", os.path.join(HERE, "apps.json") + sep + ".",
           "--add-data", os.path.join(CORE, "versions.json") + sep + ".",
           "--add-data", os.path.join(CORE, "framework_profiles.json") + sep + ".",
           "--hidden-import", "car_install", "--hidden-import", "compat_check"]
    if SYSTEM == "windows" and os.path.isfile(os.path.join(HERE, "dds.ico")):
        cmd += ["--icon", os.path.join(HERE, "dds.ico")]
    subprocess.run(cmd + [os.path.join(HERE, "deck_installer.py")], check=True)
    n = copy_sets(out)
    write_readmes(out, SYSTEM)
    shutil.rmtree(work, ignore_errors=True)
    exe = os.path.join(out, "OwlDriveInstaller.exe" if SYSTEM == "windows" else "OwlDriveInstaller")
    print("%s package: %s  (%d apps, %.1f MB, program %.1f MB)" % (SYSTEM, out, n, size_mb(out), os.path.getsize(exe) / 1e6))


if __name__ == "__main__":
    check_page()
    check_sets()
    os.makedirs(DIST, exist_ok=True)
    build_source()
    if "--source-only" not in sys.argv:
        build_program()
