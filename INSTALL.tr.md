<p align="center">
  <a href="INSTALL.md">English</a> · <b>Türkçe</b> · <a href="INSTALL.ru.md">Русский</a>
</p>

# OwlDrive kurulumu

Yükleyici bilgisayarınızda çalışır ve uygulamaları ENET kablosu üzerinden NBT'ye gönderir. Kablo yalnızca kurulum için
gerekir; sonrasında uygulamalar aracı kablo olmadan okur.

İçindekiler: [Gerekenler](#gerekenler) · [Windows](#windows) · [Yükleyici sayfası](#yükleyici-sayfası) ·
[Kurulumdan sonra](#kurulumdan-sonra) · [Mac, Linux ve kaynak koddan çalıştırma](#mac-linux-ve-kaynak-koddan-çalıştırma) ·
[Bir sorun çıkarsa](#bir-sorun-çıkarsa)

## Gerekenler

- NBT Evo'lu (iDrive 5 ya da 6) ve geniş ekranlı bir BMW. Ana sayfadaki
  [Hangi araçlar](README.tr.md#hangi-araçlar) bölümüne bakın.
- Bir **ENET kablosu** (OBD'den ağ fişine) ve ağ girişi ya da ağ adaptörü olan bir bilgisayar.
- **NBT'de açılmış SSH erişimi.** Bunu [Bavarian SSH Client](https://ssh.bavarian-aa.uk/) yapar. SSH, NBT her
  yeniden başladığında tekrar kilitlenir; bu yüzden kurulumdan hemen önce açın.

Başlamadan önce: aracı park edin, iDrive'ı uyandırın, kabloyu OBD soketine ve bilgisayara takın.

## Windows

Başka hiçbir şey kurmanız gerekmez.

**1. İndirin:** `OwlDriveInstaller-windows.zip` dosyasını
[son sürüm sayfasından](https://github.com/mygse/dds-owldrive-mg1/releases/latest) indirin ve arşivi açın. Karşınıza şu klasör çıkar:

<img src="docs/img/install-folder.png" alt="Açılmış klasör: apps, backups, OwlDriveInstaller.exe, README.txt" width="656">

| Öğe | Nedir |
|---|---|
| `OwlDriveInstaller.exe` | Yükleyici. `apps` klasörünün yanında kalsın. |
| `apps` | Yükleyicinin kurabileceği uygulamalar. |
| `backups` | İlk açılışta oluşturulur. Başkalarına ait uygulamaların kopyaları, kaldırılmadan ya da değiştirilmeden önce buraya kaydedilir. |
| `README.txt` | Bu kılavuzun kısa hali. |

**2. `OwlDriveInstaller.exe` dosyasına çift tıklayın.**

Program imzalı olmadığı için Windows ilk seferinde "Windows kişisel bilgisayarınızı korudu" (Windows protected your PC) uyarısını
gösterebilir. **Ek bilgi** (More info), ardından **Yine de çalıştır** (Run anyway) seçeneğine tıklayın. Bazı virüs tarayıcıları da
bunun gibi tek dosyalık programlara şüpheyle yaklaşır.

Küçük bir metin penceresi açılır ve yükleyici sayfası tarayıcınızda görünür:

<img src="docs/img/install-window.png" alt="Yükleyicinin metin penceresi: OwlDrive Installer is running" width="100%">

Sayfayı kullanırken **bu pencereyi açık tutun**. Kapatırsanız yükleyici durur. Sayfa kendiliğinden açılmadıysa penceredeki
adresi tarayıcınıza kopyalayın.

## Yükleyici sayfası

Sayfa sizi numaralı adımlarla yönlendirir. 4. adımda onaylayana kadar araçta hiçbir şey değişmez.

<img src="docs/img/installer-overview.tr.png" alt="Yükleyici sayfası: aracı kontrol edin ve NBT'de ne olduğunu görün" width="100%">

**Aracımda çalışır mı?** Kablo takılı ve kontak açıkken "Aracımı kontrol et" (Check my car), uygulamaların kullandığı her
değeri kontrol ünitelerine sorar ve hangi uygulamaların çalıştığını listeler. Yalnızca okur ve hiçbir şeyin kurulu olmasını
gerektirmez. "xDrive geçiş testi" (xDrive switch test), arkadan itiş komutunu yalnızca P konumunda, kablo üzerinden bir kez
gönderir ve geri döner. İki rapor da paylaşılabilir: şasi numarası içermezler.

**1. Aracı kontrol edin.** Bu adım yalnızca okur. NBT'nin yazılımını, framework'ünü ve ekranını belirler; bu
uygulamalarla uyuşmayan bir NBT'yi reddeder. Sağdaki günlük her adımı gösterir.

**2. NBT'de ne olduğunu görün.** Bu yükleyiciden ya da başka birinden gelen tüm uygulama klasörleri listelenir. Her biri
için Kalsın (Keep) ya da Kaldır (Remove) seçersiniz. Başka yükleyicilerin uygulamalarına, siz Kaldır'ı seçmedikçe asla dokunulmaz.

<img src="docs/img/installer-apps.tr.png" alt="Yükleyici sayfası: uygulamaları seçin" width="100%">

**3. Uygulamaları seçin.** İstediklerinizi işaretleyin. Her uygulamada menü adresi, araçta zaten kurulu olup olmadığı ve komut
gönderip gönderemediği yazar. Aynı menü adresini kullanan iki uygulama birlikte yüklenemez: sayfa hangi ikisinin çakıştığını
söyler ve bu çözülene kadar kurulum yapmaz. İkisini de tutmak için OwlDrive uygulamasına burada başka bir menü adresi verin.
Uygulamalar bu sayfanın gösterildiği dilde kurulur: İngilizce, Türkçe ya da Rusça.

<img src="docs/img/installer-confirm.tr.png" alt="Yükleyici sayfası: değişiklikleri onaylayın" width="100%">

**4. Onaylayın.** Sayfa nelerin kurulacağını, değiştirileceğini, kaldırılacağını ve kalacağını tam olarak gösterir. "Evet,
uygula" (Yes, do it) düğmesine basın. Ardından her dosya NBT'den geri okunur ve karşılaştırılır.

**5. Kayıtlı kopyalar.** Başkasına ait bir uygulama kaldırılmadan ya da değiştirilmeden önce bir kopyası `backups` klasörüne
indirilir ve kontrol edilir. Bu adım kopyaları listeler; Geri yükle (Restore), bir kopyayı aynen kaydedildiği gibi geri koyar.

## Kurulumdan sonra

1. iDrive'ı yeniden başlatın: ekran kararana kadar ses düğmesini basılı tutun.
2. Uygulamalar **Aracım** (My Vehicle) menüsünün altındadır.
3. Kabloyu çıkarın. Uygulamalar onsuz okur.

Sayfada ayrıca kablo olmadan çalışan bağlantı için yalnızca okuyan bir test vardır; bir sorun bildirmek isterseniz günlükleri de
alabilir.

## Mac, Linux ve kaynak koddan çalıştırma

Mac ve Linux için henüz hazır bir program yok. Yükleyici bir Python programıdır; bu yüzden orada Python kuruluysa
çalışır (Python 3.11 ile test edildi).

İndirdiğiniz repo klasöründe **Terminal** (Windows'ta PowerShell) açın ve şunları yazın:

```
cd installer
python -m pip install paramiko==2.8.1 cryptography==41.0.2 six
python deck_installer.py
```

Bunlar terminal komutlarıdır. Python'un kendi `>>>` satırına yazılırsa "SyntaxError: invalid syntax" hatası verirler.

## Bir sorun çıkarsa

| Gördüğünüz | Yapmanız gereken |
|---|---|
| "Windows kişisel bilgisayarınızı korudu" (Windows protected your PC) | Ek bilgi, ardından Yine de çalıştır. |
| Sayfa açılmıyor | Metin penceresindeki adresi tarayıcınıza kopyalayın. |
| Bavarian SSH Client, "Opening the debug gate" adımında "connection was forcibly closed" hatasıyla duruyor | Kapatın ve **Yönetici olarak çalıştır** (Run as administrator) ile yeniden başlatın. |
| Kontrol, NBT'ye ulaşamıyor | Kablo takılı mı, iDrive uyanık mı, NBT'nin son yeniden başlatılmasından sonra SSH açıldı mı? |
| `cd installer` komutundan sonra "SyntaxError: invalid syntax" | Python'un içindesiniz. Kapatın ve Terminal ya da PowerShell kullanın; isterseniz bunun yerine Windows programını kullanın. |
| Kütüphane kurulumu bir derleme hatasıyla başarısız oluyor | Python sürümünüz büyük olasılıkla sabitlenmiş kütüphaneler için fazla yeni. Python 3.11 ya da Windows programını kullanın. |
| Kontrol, NBT'yi reddediyor | Bu uygulamaların derlendiği framework ile uyuşmuyor. Hiçbir şey değiştirilmedi. Lütfen günlüğü ekleyerek bir issue açın. |
| Bir uygulama "Our apps are paused" (uygulamalarımız duraklatıldı) yazısını gösteriyor | iDrive, her seferinde bir dakika dolmadan, birkaç kez yeniden başladı. Resume'a basın, iDrive'ı bir dakikadan uzun süre çalışır bırakın ya da yükleyicinin 2. adımındaki "Duraklatmayı bitir" (End the pause) düğmesini kullanın. |
| Bir uygulama Aracım menüsünde görünmüyor | iDrive'ı bir kez daha yeniden başlatın. İki uygulama aynı menü adresini paylaşıyorsa yalnızca biri yüklenir; menü adreslerini 3. adım gösterir. |

**Araç olmadan denemek:** `OwlDriveInstaller.exe --demo` (ya da `python deck_installer.py --demo`) bir NBT'yi simüle
eder; böylece her adıma güvenle bakabilirsiniz.

**Yükleyici kiminle haberleşir:** yalnızca bilgisayarınız ve NBT ile. İnternete hiçbir şey gönderilmez.

**Araca komut gönderebilen uygulamalar** (yalnızca düğmelerine basıp onayladığınızda): Health Owl (arıza silme),
xDrive Owl ve Exhaust Owl.
Geri kalan her şey yalnızca okur.
