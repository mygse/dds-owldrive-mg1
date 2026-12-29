<p align="center">
  <a href="README.md">English</a> · <b>Türkçe</b> · <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  <a href="https://ddsperf.com">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/img/logo-yellow.png">
      <img src="docs/img/logo-black.png" alt="DDS Performance" width="340">
    </picture>
  </a>
</p>

<h1 align="center">OwlDrive</h1>

<p align="center">
  <b>iDrive ekranınız artık bir arıza tespit ve canlı sürüş verisi aracı.</b><br>
  BMW NBT Evo (iDrive 6) ve Bosch MG1 motor kontrol ünitesi için uygulamalar.<br>
  Doğrudan NBT'nin üzerinde çalışırlar; OBD soketine hiçbir şey takılmaz.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/licence-MIT-ffc20e" alt="MIT lisansı">
  <img src="https://img.shields.io/badge/head%20unit-NBT%20Evo%20%C2%B7%20iDrive%206-ffc20e" alt="NBT Evo, iDrive 6">
  <img src="https://img.shields.io/badge/engine%20unit-Bosch%20MG1-ffc20e" alt="Bosch MG1">
  <img src="https://img.shields.io/badge/proven%20on-one%20car%20so%20far-555555" alt="Şimdiye kadar tek araçta kanıtlandı">
</p>

<p align="center">
  <a href="#dyno-owl-idrive-ekranınızda-dyno-verisi"><img src="docs/img/car-dyno.jpg" alt="Tam gaz bir turdan sonra bir BMW G30'un iDrive ekranında Dyno Owl: motor devrine göre tork ve güç" width="100%"></a>
  <br><sub>Geliştirme aracında gerçek bir turun ardından Dyno Owl: motor kontrol ünitesinin bildirdiği değerlerle 3050 rpm'de 451 Nm, 6250 rpm'de 339 hp.</sub>
</p>

<p align="center">
  <a href="#yenilikler">Yenilikler</a> ·
  <a href="#dyno-owl-idrive-ekranınızda-dyno-verisi">Dyno Owl</a> ·
  <a href="#uygulamalar">Uygulamalar</a> ·
  <a href="#hangi-araçlar">Hangi araçlar</a> ·
  <a href="INSTALL.tr.md">Kurulum kılavuzu</a> ·
  <a href="#aracınızı-eklememize-yardım-edin">Aracınızı eklememize yardım edin</a>
</p>

<p align="center">
  <b><a href="https://github.com/mygse/dds-owldrive-mg1/releases/latest">Windows için yükleyiciyi indirin</a></b>
  &nbsp;·&nbsp; <a href="INSTALL.tr.md">Kurulum kılavuzu</a>
</p>

---

## Yenilikler

v2.40'tan beri her uygulamanın kendi sürüm numarası var ve bu numara yalnızca o uygulama değiştiğinde artıyor. Her yayın, içindeki en yüksek uygulama sürümünün adını taşır:

| Uygulama | Menü sayfası | Tam ekran |
| --- | --- | --- |
| Sport Owl | v1.20 | v2.42 |
| Track Owl | v1.26 | v2.43 |
| Tuning Owl | v1.23 | v2.43 |
| Health Owl | v1.19 | v2.42 |
| xDrive Owl | v1.22 | v2.42 |
| Dyno Owl | - | v2.43 |
| Launch Owl | v1.16 | - |
| Exhaust Owl | v1.14 | - |

| Sürüm | Kısaca | Araçta |
| --- | --- | --- |
| **v2.43** (2026-12-28; tüm uygulamalar, yukarıdaki tabloya bakın) | Tüm uygulamalar artık Türkçe ve Rusça da var; yükleyici, sayfası hangi dilde gösteriliyorsa o dildeki uygulamaları kuruyor. Düzeltmeler: tam ekran sayfalarında satırlar orta nokta ya da derece işaretinden sonra kesiliyordu; iDrive'ın art arda yeniden başlamasından sonraki duraklatma v2.42'de çalışmıyordu; xDrive Owl'un onay sayfası güvenlik satırının tamamını gösteriyor. Tüm uygulamaları birlikte kurun | henüz test edilmedi |
| **v2.42** (2026-12-28; tüm uygulamalar, yukarıdaki tabloya bakın) | Yalnızca güvenlik sağlamlaştırması: bağlantı programı, far testi komutunu iletmeden önce aracın durduğunu kendisi kontrol ediyor; uygulamaların duraklatma işareti de başka bir yere yönlendirilemiyor. Tüm uygulamaları birlikte kurun | kuruldu ve çalışıyor |
| **v2.41** (2026-12-27; tüm uygulamalar) | Health Owl kayıtlı arızaları silebiliyor: tek ünitede ya da tümünde, yalnızca araç P konumunda dururken. iDrive art arda üç kez kısa sürede yeniden başlarsa tüm uygulamalar kendini duraklatıyor. Tüm uygulamaları birlikte kurun | test edildi; silme isteği üniteye ulaştı, ünite reddetti; duraklatmaya şimdiye kadar hiç gerek olmadı |
| **v2.40** (2026-12-27; Track Owl, Tuning Owl, Dyno Owl) | Düzeltme: bağlantıdaki kısa bir duraklamadan sonra bazı değerler yarım dakikaya kadar boş kalıyordu; şanzıman sıcaklığı artık doğru kaynaktan okunuyor | test edildi |
| **v2.37** | Yeni uygulama Dyno Owl: tam gaz bir turu kaydeder; tork, güç, turbo basıncı ve ateşleme avansını motor devrine göre gösterir. Engine Owl'un yerini alır. Gaz pedalı, Tuning Owl ve Track Owl'da değer olarak seçilebiliyor; xDrive geçişi her tekrardan önce P konumunu yeniden kontrol ediyor | test edildi |
| **v2.36** | Track Owl (menü sayfası): şeritlerin yerine devir yayı, büyük hız göstergesi, turbo basıncı çubuğu ve altı satır; Tuning Owl ve Track Owl 28 değerlik ortak bir liste kullanıyor; Launch Owl: Clear records düzeltmesi | test edildi |
| **v2.35** | Yükleyici: "Aracımı kontrol et" (Check my car) hangi uygulamaların aracınızda çalıştığını söylüyor, ayrıca bir xDrive geçiş testi var; Tuning Owl: şanzıman sıcaklığı | test edildi |
| **v2.34** | Track Owl (menü sayfası): yeni görünüm, sekiz kutu yerine hareketli gösterge şeritleri | test edildi |
| **v2.33** | Yalnızca yükleyici: kablo olmadan çalışan bağlantının testi, sorunsuz çalışan bir araçta artık hata bildirmiyor | yükleyici değişikliği |
| **v2.32** | Düzeltme: Track Owl (menü sayfası), Configure gauges: Change düğmeleri çalışmıyordu | test edildi |
| **v2.31** | Her uygulamada aynı turbo basıncı değeri (Track Owl ve Engine Owl artık Sport Owl ile aynı) | test edildi |
| **v2.30** | Düzeltme: araçtan kısa süre yanıt gelmemesi artık canlı sayfanın tamamını boşaltmıyor | test edildi |
| **v2.29** | xDrive Owl: arkadan itişe geçiş için artık ENET kablosu gerekmiyor; geçiş sayfasında düzeltme | test edildi |
| **v2.28** | Düzeltme: Health Owl, motor kontrol ünitesi dışındaki tüm ünitelerin arızalarını gözden kaçırabiliyordu | test edildi |
| **v2.27** | Anlık bir aksama artık bir değeri 30 saniye boyunca boş bırakmıyor | test edildi (Sport Owl) |
| **v2.26** | Track Owl: motor yağı sıcaklığı | test edildi |
| **v2.25** | xDrive Owl: arkadan itişe geçiş çalışıyor; Sport Owl çubukları 40 psi / 700 Nm / 600 hp | test edildi |
| **v2.23** | Tam ekran uygulamalarda dokunmatik kullanım; Python gerektirmeyen Windows yükleyicisi | test edildi |
| **v2.22** | 3, 4, 6 ve 8 silindir için tek Tuning Owl (V8 yalnızca BMW'nin dosyalarına dayanıyor) | altı silindirli bir araçta test edildi |
| **v2.21** | Sport, Engine ve Track Owl tek istekte birden fazla değer okuyor | test edildi |
| **v2.20** | Health Owl: Primary scan ve Full scan | test edildi |
| **v2.16 - v2.19** | Önce kablo olmadan bağlantı, daha hızlı açılış, diğer MG1 motorların tanınması | test edildi |

Tam liste [CHANGELOG.md](CHANGELOG.md) dosyasında (İngilizce). "Test edildi", geliştirme aracında o sürümün çalıştığı ve aracın kullanıcısı tarafından kullanıldığı anlamına gelir: her sürüm araca kurulur ve onunla yola çıkılır; çalışmayan ne varsa sonraki satırlardan birinde düzeltme olarak geri döner.

## Neden OwlDrive

- **Kablo yok, dongle yok, telefon yok.** Uygulamalar aracı, NBT'nin kendi dahili teşhis bağlantısı üzerinden okur.
- **iDrive ekranınızda dyno verisi.** [Dyno Owl](#dyno-owl-idrive-ekranınızda-dyno-verisi) tek bir tam gaz turu kaydeder; tork, güç, turbo basıncı ve avansı motor devrine göre çizer.
- **MG1 için yapıldı.** Hedef ve gerçek turbo basıncı, rail basıncı, ateşleme avansı, silindir başına vuruntu.
- **Yalnızca okur**; siz bir düğmeye basıp onaylamadıkça (üç uygulama komut gönderebilir).
- **Açık.** MIT lisansı; kaynak kodlar, testler ve yükleyici, hepsi burada.

## Uygulamalar

Uygulamaların çoğunun yan yana kurulabilen iki sürümü var: kendi çizimimizi kullanan **tam ekran** ve standart iDrive
görünümündeki **menü sayfası**. Tüm fotoğraflar geliştirme aracında, OBD soketinde hiçbir şey takılı değilken
çekildi.

### Dyno Owl: iDrive ekranınızda dyno verisi

**ARM'a basın, düz bir yol bulun, bir kez tam gaz verin. Ayağınızı çekin: tork ve güç eğriniz ekranda.**
Laptop yok, kablo yok, telefon yok, başlatılacak bir kayıt uygulaması yok: NBT turu kendisi kaydeder ve çizer.

- **Kendi başlar, kendi durur.** Kayıt tam gazda başlar; ayağınızı gazdan çektiğinizde, vites değiştiğinde ya da motor
  artık devir kazanmadığında biter.
- **Her tur için üç sayfa, hepsi motor devrine göre, 100 rpm başına bir nokta:** tork ve güç; hedef ve gerçek turbo
  basıncı; vuruntu kaynaklı avans düşüşünün işaretlendiği ateşleme avansı.
- **Öncesi ve sonrası.** Son on tur NBT'de saklanır ve iki tur üst üste bindirilebilir. Map'i, yakıtı ya da
  emişi değiştirin, yeniden tam gaz verin, ne fark ettiğini görün.
- **MG1 için yapıldı.** Motor kontrol ünitesinin kendi tork, hedef turbo basıncı ve avans değerlerini okur; yani bir map değişikliğinin ne yaptığını gösteren değerleri.

<img src="docs/img/car-dyno.jpg" alt="Üçüncü viteste tam gaz bir turdan sonra araçta Dyno Owl: 451 Nm, 339 hp, en yüksek turbo basıncı 12.6 psi, 4500 rpm'den itibaren işaretli vuruntu kaynaklı avans düşüşü" width="100%">

<sub>Geliştirme aracında (B58, yazılımlı) üçüncü viteste gerçek bir tur. Alttaki kırmızı işaretler, motor kontrol ünitesinin avansı nerede geri çektiğini gösterir.</sub>

<table>
  <tr>
    <td width="50%"><img src="docs/img/dyno-boost.png" alt="Dyno Owl: hedef ve gerçek turbo basıncı, ateşleme avansı ve vuruntu kaynaklı avans düşüşü"></td>
    <td width="50%"><img src="docs/img/dyno-compare.png" alt="Dyno Owl: iki turun karşılaştırması"></td>
  </tr>
  <tr>
    <td align="center"><sub>Hedef ve gerçek turbo basıncı, ateşleme avansı ve vuruntu kaynaklı avans düşüşü</sub></td>
    <td align="center"><sub>Üst üste bindirilmiş iki tur</sub></td>
  </tr>
</table>

<details>
<summary>Diğer sayfalar: sonuç sayfası (çizim), kayda hazır, kayıtlı turlar</summary>
<br>
<img src="docs/img/dyno-result.png" alt="Dyno Owl: motor devrine göre tork ve güç (örnek değerlerle çizildi)" width="100%">
<img src="docs/img/dyno-ready.png" alt="Dyno Owl: kayda hazır, tam gaz bekliyor" width="100%">
<img src="docs/img/dyno-runs.png" alt="Dyno Owl: kayıtlı turlar" width="100%">
</details>

> Sınırları açıkça söyleyelim: fotoğraf geliştirme aracından; diğer görseller örnek değerlerle çizildi. Güç, motor kontrol
> ünitesinin kendi tork değerinin motor devriyle çarpımıdır: aynı araçtaki turları karşılaştırmak için iyidir, dyno sonucu
> değildir. Şimdiye kadar tek araçta test edildi. Yalnızca tam ekran. Yalnızca tam gaz vermenin yasal ve güvenli olduğu yerlerde kullanın.

### Sport Owl

Dört çubuk ve bir g-ölçer: turbo basıncı, yağ sıcaklığı, tork ve güç; her birinde ulaşılan en yüksek değerin işareti.

<table>
  <tr>
    <td width="50%"><img src="docs/img/sport.png" alt="Sport Owl, tam ekran (örnek değerlerle çizildi)"></td>
    <td width="50%"><img src="docs/img/menu-sport.jpg" alt="Sport Owl, menü sayfası, araçta"></td>
  </tr>
  <tr>
    <td align="center">Tam ekran (örnek değerlerle çizildi)</td>
    <td align="center">Menü sayfası (fotoğraf)</td>
  </tr>
</table>

Çubukların üst sınırı başlangıçta 40 psi, 700 Nm ve 600 hp'dir; aracınız daha fazlasını gösterdiğinde daha büyük bir ölçeğe geçerler.

### Track Owl

Sürüş için tasarlanan sayfa. Tam ekran sürümünde tepe değeri işaretli sekiz yuvarlak gösterge var ve her birinin ne
göstereceğini siz seçiyorsunuz. Menü sayfasında (v2.36 sürümünden itibaren) 6500 rpm üzerinde kırmızı yanıp sönen bir devir
yayı, yayın içinde araç hızı, tepe değeri işaretli bir turbo basıncı çubuğu ve 28 değer arasından seçtiğiniz altı satır
bulunur. Sıcaklık düşükken satır mavi, fazla yüksekken kırmızı olur. İkisinde de altı renk seçeneği var.

<table>
  <tr>
    <td width="50%"><img src="docs/img/car-track.jpg" alt="Track Owl, tam ekran, araçta"></td>
    <td width="50%"><img src="docs/img/menu-track-arc.png" alt="Track Owl, menü sayfası, HMI emülatöründe"></td>
  </tr>
  <tr>
    <td align="center">Tam ekran</td>
    <td align="center">Menü sayfası (v2.36, uydurma değerlerle HMI emülatöründen alınmış görüntü)</td>
  </tr>
</table>

### Tuning Owl

Motor kontrol ünitesi ne istiyor, ne alıyor ve her değer bu sürüşte ne kadar oynadı. Üç, dört, altı ve sekiz silindir için
silindir başına vuruntu ve tekleme. v2.36 sürümünden itibaren satırlara 30 seçenekten istediğinizi koyabilirsiniz; aralarında
araç hızı, vites, hava kütlesi, lambda, yakıt düzeltmeleri (fuel trim) ve akü voltajı da var.

<img src="docs/img/tuning.png" alt="Tuning Owl, tam ekran: hedef, gerçek ve sürüş boyunca görülen aralık" width="100%">

<table>
  <tr>
    <td width="50%"><img src="docs/img/menu-tuning.jpg" alt="Tuning Owl, menü sayfası, araçta"></td>
    <td width="50%"><img src="docs/img/menu-tuning-knock2.jpg" alt="Tuning Owl, menü sayfası: silindir başına vuruntu ve tekleme, araçta"></td>
  </tr>
  <tr>
    <td align="center">Menü sayfası: hedef, gerçek, en düşük, en yüksek</td>
    <td align="center">Menü sayfası: vuruntu ve tekleme</td>
  </tr>
</table>

<details>
<summary>Diğer tam ekran sayfaları: vuruntu, sorgulama, özelleştirme</summary>
<br>
<img src="docs/img/tuning-knock.png" alt="Tuning Owl: silindir başına vuruntu ve tekleme" width="100%">
<img src="docs/img/tuning-probe.png" alt="Tuning Owl: sorgulama sayfası, motor kontrol ünitesinin verdiği yanıtlar" width="100%">
<img src="docs/img/tuning-customise.png" alt="Tuning Owl: satırları özelleştirme" width="100%">
</details>

### xDrive Owl

Tork nereye gidiyor: ön ve arka aksa giden Nm, yüzde olarak dağılım, hız, vites ve oran.

<table>
  <tr>
    <td width="50%"><img src="docs/img/car-xdrive-driving.jpg" alt="xDrive Owl, tam ekran, 104 km/h hızda"></td>
    <td width="50%"><img src="docs/img/menu-xdrive-live.jpg" alt="xDrive Owl, menü sayfası, araç dururken"></td>
  </tr>
  <tr>
    <td align="center">Tam ekran, 104 km/h hızda</td>
    <td align="center">Menü sayfası, araç dururken</td>
  </tr>
</table>

Bir düğme arkadan itişe geçirir. Önce onay ister ve yalnızca araç P konumunda dururken çalışır. v2.28 sürümüne kadar (bu
sürüm dahil) geçiş için ENET kablosu gerekir; v2.29 sürümünden itibaren kablo olmadan çalışan bağlantı üzerinden yapılır.

**Aracınızda ne beklemelisiniz.** Kararı uygulama değil, aracın denge kontrol sistemi verir. Şimdiye kadar bildirilen fabrika
çıkışı araçlarda (issue #1) sistem geçişi yalnızca **motor kapalıyken** (kontak tam açık) kabul ediyor ve motor
çalıştırıldığında kendiliğinden dört tekerlekten çekişe dönüyor. Bu projenin geliştirildiği, motoru değiştirilmiş araçta ise
geçiş motor çalışırken de yapılabiliyor ve kontak bir kez kapatılıp açılana kadar kalıyor; istisna olan o araçtır.

<details>
<summary>Diğer sayfalar: arkadan itişe geçiş</summary>
<br>
<table>
  <tr>
    <td width="50%"><img src="docs/img/xdrive-confirm.png" alt="xDrive Owl: arkadan itiş onayı"></td>
    <td width="50%"><img src="docs/img/xdrive-rwd.png" alt="xDrive Owl: arkadan itiş"></td>
  </tr>
  <tr>
    <td align="center">Herhangi bir şey göndermeden önce sorar</td>
    <td align="center">Arkadan itiş</td>
  </tr>
</table>
<img src="docs/img/menu-xdrive.jpg" alt="xDrive Owl, menü sayfası: modu okuma, arkadan itiş isteme, dört tekerlekten çekişe dönme" width="60%">
</details>

### Health Owl

Aracın kontrol ünitelerindeki kayıtlı arızaları okur. **Primary scan** on iki ana üniteyi sorgular ve hızlıdır;
**Full scan** araçta bulunabilecek tüm üniteleri sorgular. Menü sayfası olarak da var.

**Arıza silme** (araçta şimdiye kadar: istek kablo olmadan çalışan bağlantı üzerinden gider ve ünitenin yanıtı gösterilir; denenen tek ünite isteği reddetti, yani araçta henüz hiçbir arıza silinmedi): tek bir ünitede ya da tam taramada arıza gösteren tüm ünitelerde.

- Yalnızca araç P konumunda dururken çalışır. Hız ve vites seçici, her bir üniteden önce hem uygulama hem de bağlantı
  programı tarafından yeniden okunur.
- Ekranın farklı yerlerinde olmak üzere iki kez onay ister.
- Ardından kendiliğinden yeniden tarar. Neyin silinmiş sayılacağını yalnızca bu tarama belirler; hâlâ var olan bir arıza geri
  gelir. Yanıt vermeyen bir üniteye ikinci kez istek gönderilmez.
- Neler kaybolur: arızanın kayıtlı ayrıntıları (ne zaman, kaç kez, hangi değerlerde). Bir servisin bunlara ihtiyacı varsa önce
  fotoğraf çekin. Motor kontrol ünitesindeki arızaları silmek, emisyon öz testlerini de baştan başlatır; bu yüzden egzoz emisyon ölçümünden kısa süre önce yapmayın.
- BMW birçok ünitede ikinci, gizli bir liste daha tutar. Health Owl ona dokunmaz.

<img src="docs/img/health.png" alt="Health Owl, tam ekran: arıza taraması (örnek değerlerle çizildi)" width="100%">

<details>
<summary>Diğer sayfalar: arıza silme, araç bilgisi</summary>
<br>
<img src="docs/img/health-clear.png" alt="Health Owl: silmeden önceki onay sayfası (örnek değerlerle çizildi)" width="100%">
<img src="docs/img/health-result.png" alt="Health Owl: silme ve yeniden tarama sonrası sonuç (örnek değerlerle çizildi)" width="100%">
<img src="docs/img/health-info.png" alt="Health Owl: araç bilgisi" width="100%">
</details>

> Bu görsel örnek değerlerle çizildi. Arıza açıklamaları BMW'nin metinleridir ve bu projenin parçası değildir; bu yüzden
> Health Owl kodları gösterir. BMW'nin servis yazılımı sizde varsa `tools/gen_dtc_text.py`, açıklama dosyalarını kendi
> kurulumunuzdan oluşturur.

### iDrive sürekli yeniden başlıyorsa

BMW, NBT'nin çökmelerini sayar ve sayı çok artınca veri klasörünü, kurulu tüm uygulamalarla birlikte siler. Bu noktaya
gelmemek için OwlDrive uygulamaları da sayar: bir dakika dolmadan sona eren her iDrive açılışı sayacı bir artırır, normal bir
açılış bir azaltır. Üçte uygulamalar duraklar. Her biri yalnızca kısa bir not gösterir ve hiçbir şey başlatmaz; RESUME ya da
iDrive'ın bir kez normal açılması onları geri getirir. Beşte artık RESUME seçeneği yoktur. Yükleyici sayacı gösterir ve
sıfırlayabilir. Bu, riski azaltır. Bir dakikadan uzun süre sonra gelen çökmeleri kapsamaz.

### Launch Owl ve Exhaust Owl

Yalnızca menü sayfası. Launch Owl 0-100 ve 100-200 km/h sürelerini ölçer ve en iyi derecenizi saklar. Exhaust Owl fabrika
egzoz klapesini otomatik, açık ya da kapalı konuma alır.

<table>
  <tr>
    <td width="50%"><img src="docs/img/menu-launch.jpg" alt="Araçta Launch Owl"></td>
    <td width="50%"><img src="docs/img/menu-exhaust.jpg" alt="Araçta Exhaust Owl"></td>
  </tr>
  <tr>
    <td align="center">Launch Owl</td>
    <td align="center">Exhaust Owl</td>
  </tr>
</table>

## Hangi araçlar

**Tek araçta kanıtlandı:** BMW G30, iDrive 6'lı NBT Evo, Bosch MG1CS201 (altı silindirli B58), ZF 8HP otomatik şanzıman, xDrive.

**Teoride**, araçta değil BMW'nin yazılım dosyalarında kontrol edildi: aşağıdaki tüm modellerin iDrive 5 ya da 6'lı ve geniş
1440x540 ekranlı olanları. Bu araçlardaki MG1 motor kontrol üniteleri, uygulamalarımızın gönderdiği isteklerin tümünü tanıyor.

| Model | Kod | Motorlar | Model adları |
|---|---|---|---|
| 5 Serisi Sedan, Touring | G30, G31 | B48, B46, B58 | 520i, 528i, 530i, 530e, 535i, 540i |
| 5 Serisi uzun dingil mesafesi | G38 | B48, B58 | 520Li, 525Li, 530Li, 540Li |
| 6 Serisi Gran Turismo | G32 | B48, B58 | 630i, 640i |
| 7 Serisi | G11, G12 | B48, B58 | 730i, 730Li, 740i, 740Li, 740e |
| X3 | G01 | B48, B46, B58 | X3 sDrive20i, xDrive20i, sDrive30i, xDrive30i, M40i |
| X3 uzun dingil mesafesi | G08 | B48 | X3 xDrive25i, xDrive28i, xDrive30i |
| X4 | G02 | B48, B46, B58 | X4 xDrive20i, xDrive30i, M40i |
| X3 M, X4 M | F97, F98 | S58 | X3 M, X4 M |

Araç üzerinde doğrulanmamış bir motor kontrol ünitesinde uygulamalar bunu ekranda belirtir. Yükleyici, herhangi bir şey
yazmadan önce NBT'yi ve ekranı kontrol eder.

<details>
<summary>Bu liste neyi garanti etmez ve hangi araçlar listede yok</summary>
<br>

- **Yalnızca iDrive 5 ya da 6'lı araçlar.** Aynı modellerin iDrive 7 ile üretilen daha yeni örneklerinde NBT değil, başka bir ünite vardır.
- **Yalnızca geniş ekran.** Tam ekran uygulamalar 1280x480 ekrana ölçeklenebilir, ama bunu böyle bir ekranda henüz kimse
  görmedi. Daha eski 800x480 ve 960x480 ekranları yükleyici kabul etmez.
- **Ekrandaki sayılar.** Motor kontrol ünitesinin bir isteği tanıdığı kontrol edildi; her değerin her motorda aynı şekilde
  ölçeklendiği ise edilmedi.
- **Değiştirilmiş motor yazılımı**, BMW'nin dosyalarından farklı olabilir.
- **xDrive Owl** için xDrive ve 8 ileri otomatik şanzıman gerekir. **Exhaust Owl** için fabrika egzoz klapesi gerekir.

Listede olmayanlar:

- **F kasa 1, 2, 3 ve 4 Serisi** (F20 - F36): motor kontrol ünitesi teoride uyuyor, ekran uymuyor.
- **Dizel motorlar** (B37, B47, B57): farklı bir motor kontrol ünitesi ailesi.
- **V8 motorlar** (S63, N63: iDrive 6'lı F90 M5, M550i, 750i): v2.22 sürümünden beri Tuning Owl bu araçların motor kontrol
  ünitelerini tanıyor ve 5-8 numaralı silindirler için ikinci üniteyi okuyor. Yalnızca BMW'nin dosyalarına dayanarak yapıldı; henüz hiçbir V8 araçta çalıştırılmadı.
- **V12, önden çekişli modeller ve Mini:** incelenmedi.

</details>

<details>
<summary>Geliştirme aracında tam olarak neler kanıtlandı</summary>
<br>

| Ne | Durum |
|---|---|
| Her uygulamada kablo olmadan okuma | Kanıtlandı |
| Sürüş sırasında yağ sıcaklığı ve basıncı, hava kütlesi, xDrive tork değerleri | Kanıtlandı |
| Yükleyici | Kanıtlandı |
| v2.28 sürümüne kadar her şey (bu sürüm dahil); dokunmatik kullanım ve xDrive Owl'un arkadan itişe geçişi (ENET kablosuyla) dahil | Kanıtlandı |
| v2.29 - v2.42: ENET kablosu olmadan arkadan itişe geçiş, kısa süreli yanıtsızlıkta canlı sayfalar, tek turbo basıncı değeri, yeni Track Owl menü sayfası, Tuning Owl ile Track Owl'un ortak değer listesi, kayıtlı turlarla Dyno Owl, şanzıman sıcaklığı | Kanıtlandı |
| Health Owl'da arıza silme | İstek kablo olmadan çalışan bağlantı üzerinden gider ve ünitenin yanıtı gösterilir. Şimdiye kadar tek bir ünitede denendi, o da isteği reddetti (koşullar uygun değil); araçta henüz hiçbir arıza silinmedi |
| iDrive'ın art arda yeniden başlamasından sonraki duraklatma | Geliştirildi, bilgisayarda ve emülatörde test edildi; araçta şimdiye kadar hiç gerek olmadı. v2.42'de çalışmıyordu; v2.43'te düzeltildi |
| Türkçe ve Rusça uygulamalar | Hazırlandı, bilgisayarda ve emülatörde kontrol edildi; henüz araçta denenmedi |
| Başka herhangi bir motor kontrol ünitesi, dört silindirli bir araç, xDrive'sız bir araç | Araçta test edilmedi |

Araca komut gönderebilen uygulamalar (yalnızca düğmelerine basıp onayladığınızda): Health Owl (arıza silme),
xDrive Owl ve Exhaust Owl.
Geri kalan her şey yalnızca okur.

</details>

## Kurulum

**Windows:** `OwlDriveInstaller-windows.zip` dosyasını
[son sürüm sayfasından](https://github.com/mygse/dds-owldrive-mg1/releases/latest) indirin, arşivi açın ve
`OwlDriveInstaller.exe` dosyasına çift tıklayın. Başka hiçbir şey kurmanız gerekmez.

Bir ENET kablosu ve NBT'de açılmış SSH erişimi gerekir. Kablo yalnızca kurulum içindir.

Uygulamalar İngilizce, Türkçe ve Rusça olarak, her dil için ayrı hazırlanmıştır. Yükleyici, sayfası hangi dilde gösteriliyorsa
o dildeki uygulamaları kurar; bir araçta aynı anda tek dil bulunur. Teknik terimler ve BMW'nin arıza açıklamaları İngilizce kalır.

**[Kurulum kılavuzunda](INSTALL.tr.md)** resimleriyle birlikte tüm adımlar, Mac ve Linux ile bir sorun çıktığında
yapılacaklar var.

<img src="docs/img/installer-overview.tr.png" alt="OwlDrive yükleyicisi: aracı kontrol edin ve NBT'de ne olduğunu görün" width="100%">

Yükleyici önce aracı kontrol eder, NBT'de ne olduğunu gösterir ve siz onaylayana kadar hiçbir şeyi değiştirmez.

## Aracınızı eklememize yardım edin

Yukarıdakinden farklı bir MG1 aracınız varsa iki dakikada yardımcı olabilirsiniz:

1. Tuning Owl'u kurun.
2. **DID probe** sayfasını açın ve **Probe** düğmesine basın.
3. Sonucun her sayfasını fotoğraflayın; fotoğrafları, aracınızın modelini ve motorunu yazarak bir issue açın.

Bu liste, motor kontrol ünitenizin hangi isteklere yanıt verdiğini gösterir; yeni motor kontrol üniteleri de bu sayede eklenir.

## Arıza açıklamaları

Health Owl arıza kodlarını gösterir. Açıklamalar BMW'nin metinleridir ve bu projenin parçası değildir. BMW'nin servis
yazılımı sizde varsa `tools/gen_dtc_text.py`, açıklama dosyalarını kendi kurulumunuzdan oluşturur.

## Geliştiriciler için

- **Kaynak kodlar:** `src/` uygulamaları, kablo olmadan çalışan bağlantıyı ve veri katmanlarını; `src/fullscreen/` tam ekran çizim
  programını içerir.
- **Derleme:** uygulamalar QNX 6.5 derleyicisiyle, NBT'nin kendi HMI framework kütüphanelerine karşı derlenir;
  ikisi de burada dağıtılamaz. Derleyici seçeneklerinin tamamı `tools/build.sh` dosyasındadır. Derlenmiş uygulamalar
  `installer/apps/` klasöründedir.
- **Testler:** `bash tests/run_all.sh` (gcc ve python3 kurulu Linux ya da WSL), veri katmanlarını simüle edilmiş kontrol
  ünitelerine karşı çalıştırır. Araç gerekmez.

## Lisans ve teşekkür

MIT, bkz. `LICENSE`. Diğer projelerden uyarlanan bölümler kendi bildirimlerini korur, bkz. `THIRD-PARTY-NOTICES.md`.

Kablo olmadan çalışan teşhis bağlantısı, gateway yardımcı kodları ve tam ekran çizim programının pencere yönetimi, MIT lisanslı koddan
uyarlanmıştır; telif hakkı bildirimi `THIRD-PARTY-NOTICES.md` dosyasında ve ilgili kaynak dosyalarındadır.

---

<p align="center">
  <a href="https://ddsperf.com">DDS Performance</a> tarafından yapıldı.<br>
  BMW AG ile bağlantılı değildir ve BMW AG tarafından onaylanmamıştır. Kullanım riski size aittir.
</p>
