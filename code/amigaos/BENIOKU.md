# Jedi Academy (OpenJK) - AmigaOS 3.x, sürüm 0.2

Star Wars Jedi Knight: Jedi Academy tek oyunculu oyununun (OpenJK) AmigaOS 3.x
uyarlaması. Bu sürüm iki makine için hazırlandı:

- **PiStorm/Emu68 takılı A1200**: grafik Raspberry Pi'nin V3D GPU'sundan.
- **WinUAE ve QuarkTex NG**: grafik PC'nin ekran kartından.

İki sürüm var:

| Dosya | Grafik | Ne gerekir |
|---|---|---|
| `jasp` | MiniGL (OpenGL 1.x) | A1200'de MiniGLV3D (PiStorm3D), WinUAE'de QuarkTex NG `minigl.library` |
| `jasp_vk` | Vulkan | A1200'de VulkanV3D (`vulkan.library` ve çalışan `v3dvk-server`), WinUAE'de QuarkTex NG Vulkan |

Ana sürüm `jasp`'tır. `jasp_vk` aynı oyundur; sadece çizimi Vulkan üzerinden yapar.

**0.2 paketinde yalnızca `jasp` (MiniGL) var.** `jasp_vk` sonraki bir sürümde
gelecek. Bu belgede Vulkan için yazılanlar o sürüm içindir. `jasp_vk` yokken
JALauncher'daki *Version* seçimi kapalıdır ve MiniGL çalıştırılır.

## Gerekenler

- AmigaOS 3.x.
- FPU'lu 68040/68060 ya da Emu68. Program 68040 ve FPU için derlendi.
- Bol Fast RAM. Denendiği yerler: PiStorm/Emu68 ve WinUAE'de 512 MB Z3.
- Ses için AHI. Oyun AHI'nin varsayılan kipini kullanır (Prefs/AHI).
- JALauncher için MUI 3.8 ya da daha yenisi (`muimaster.library` 19+).
- Oyunun kendi veri dosyaları: orijinal Jedi Academy'nin `GameData/base`
  klasöründeki `assets0.pk3` ... `assets3.pk3`. Bunlar pakette yoktur; kendi
  oyununuzdan kopyalayın.

## Kurulum

1. Klasörü (`JA_Pistorm`) olduğu gibi Amiga'ya kopyalayın, örneğin `Games:`.
2. `assets0.pk3` ... `assets3.pk3` dosyalarını `base/` klasörüne koyun.
3. Kopyalarken çalıştırma biti kaybolduysa Shell'den şunu verin:
   `Protect jasp +e` ve `Protect jasp_vk +e`.
4. Başlatmanın üç yolu var:
   - **JALauncher** simgesi: ayar penceresini açar, "Start" seçilen sürümü
     başlatır.
   - `jasp` ya da `jasp_vk` simgesi: oyunu doğrudan açar.
   - Shell: `Stack 4000000` verdikten sonra `jasp` ya da `jasp_vk`.

Klasörün, JALauncher'ın, `jasp`'ın ve `jasp_vk`'nın kendi simgeleri var.
Simgelerdeki ışın kılıcının rengi: JALauncher ve `jasp` mavi, `jasp_vk` yeşil.

## JALauncher 2.0

Oyundan önce açılan ayar penceresi. 0.2 ile birlikte MUI ile yeniden yazıldı.
Ayarları `base/amiga.cfg` dosyasına yazar. Oyun bu dosyayı her açılışta okur,
bu yüzden buradaki ayarlar oyun içi menülerde değiştirilenlerin önüne geçer.

Pencere dört gruptan oluşur:

- **Start:**
  - **Version:** hangi sürümün başlayacağını seçer: *MiniGL (jasp)* ya da
    *Vulkan (jasp_vk)*.
  - **Profile:** *PiStorm (A1200)* ya da *WinUAE*. Seçilen makineye uygun
    grafik ayarlarını doldurur.
- **Graphics:** çözünürlük (640x480'den 1920x1080'e; iki sürümde de varsayılan
  800x600, A1200'de 640x480'den yalnızca 0,5-1 fps yavaş), gölge, doku süzme,
  ayrıntı dokuları, gökyüzü bulutları, çimen ve dinamik ışık.
- **For WinUAE (Vulkan):** A1200'e ağır gelen, bu yüzden varsayılan olarak
  kapalı tutulan Vulkan seçenekleri: kenar yumuşatma, anizotropik süzme, bloom
  ve gölge hacimleri.
  - Grup yalnızca *WinUAE* profili ve *Vulkan* sürümü birlikte seçiliyken
    kullanılabilir.
  - Diğer durumlarda bu ayarlar kapalı olarak kaydedilir.
  - Gölge hacimleri açıkken, Shadows *Blob* ise gölgeler hacim olarak çizilir
    (`cg_shadows 2`).
- **Game:** altyazılar.

Düğmeler: **Start** kaydeder ve seçilen sürümü başlatır, **Save** yalnızca
kaydeder, **Cancel** kaydetmeden çıkar.

**Değişiklik:** dil seçeneği JALauncher'dan kaldırıldı. Dil artık oyunun kendi
menüsünden seçiliyor: *Setup > Options > Text*. Türkçe bu listede "Türkçe"
olarak görünür. Seçtiğiniz dil kaydedilir ve sonraki açılışlarda da geçerli
olur. Eski bir `amiga.cfg`'de kalmış `se_language` satırını JALauncher kendisi
siler; o satır kalsaydı her açılışta menüdeki seçimi geri alırdı.

## Türkçe

`base/zz_turkish.pk3` şunları içerir:

- Türkçe altyazılar, görevler, brifingler ve oyun içi yazılar. Dosyalarda
  yalnızca çeviriler var. Oyun önce İngilizce metni sizin `assets`
  dosyalarınızdan yükler, Türkçeyi onun üstüne koyar. Çevrilmemiş satırlar
  İngilizce kalır.
- Yazı tiplerine Ğ İ Ş ğ ı ş harflerini ekleyen küçük yamalar (`.trpatch`).
  Yamalar oyunun yazı tiplerini içermez; oyun yazı tipini yüklerken yeni
  harfleri, sizin yazı tipinizdeki harflerin pikselleriyle kendisi kurar.
  Yama yalnızca yapıldığı yazı tipine uygulanır; bunu dosyaların özetiyle
  (hash) denetler.

Bu paket oyuna ait hiçbir metin, resim ya da yazı tipi içermez.

Dil oyunun menüsünden seçilir: *Setup > Options > Text > Türkçe*.

## Ayarlar

### MiniGL (`jasp`)

Önerilen ayarlar `base/amiga.cfg` dosyasında: çoklu doku, derlenmiş vertex
dizileri, tam boy dokular, lightmap'ler ve blob gölgeler.

MiniGL'de stencil tamponu olmadığı için gölge hacimleri (`cg_shadows 2`)
kullanılamaz.

### Vulkan (`jasp_vk`)

- A1200'de ve WinUAE'de tam ekran çalışır. Güncel VulkanV3D gerekir:
  `vulkan.library` sunucuyu (`LIBS:v3dvk-server`) kendisi başlatır.
- 0.2'den itibaren WinUAE'de de A1200'deki ayarlarla açılır: MSAA,
  anizotropik süzme, bloom ve stencil kapalıdır. İki makinede aynı görüntü ve
  aynı 68k yükü olur.

Bu özellikler JALauncher'ın *For WinUAE (Vulkan)* grubundan açılabilir. Konsoldan
açmak isteyenler için ayarlar aşağıda. Hepsi `vid_restart` ister ve WinUAE'de
kare hızını düşürür.

| Ayar | Değerler | Ne yapar |
|---|---|---|
| `r_vkmsaa` | 0, 2, 4 | kenar yumuşatma |
| `r_vkaniso` | 0, 2..16 | anizotropik doku süzme |
| `r_vkbloom` | 0, 1 | parlak yerlerin etrafında ışıma |
| `r_vkstencil` | 0, 1 | stencil tamponu; `cg_shadows 2` ile gerçek gölge hacimleri. Dövüşte 68k tarafına kare başına 40 ms'ye kadar ek yük getirir. |
| `r_vkgamma` | 0, 1 | oyunun gamma ayarı, karenin son geçişinde uygulanır |

**İlk açılış:** Vulkan sürümü ilk açılışta GPU programlarını hazırlar ve
`jasp_vk.pipelines` dosyasına kaydeder. Bu yüzden ilk harita daha yavaş
yüklenir; sonraki açılışlar bu dosyayı kullanır.

## Kare hızları (FPS)

**Ölçüm koşulları:**

- Harita `yavin1b`, gerçek kare hızı.
- FPS, oyunun kayıt dosyasındaki saniye damgaları arasında çizilen karelerin
  sayılmasıyla bulundu. Ekrana gönderme süresi de dahildir.
- Parantez içindeki değerler oyunun kendi `com_speeds` ölçümüdür. Bu ölçüm
  ekrana gönderme süresini saymaz.
- **Sakin:** oyuncu ayakta duruyor, çevrede düşman yok.
- **Dövüş:** 3 stormtrooper ve 1 reborn oyuncuya saldırıyor.

### A1200 (PiStorm/Emu68, Raspberry Pi 4, V3D 4.2)

MiniGL tam ekranda, Vulkan pencerede ölçüldü (0.2'den önce A1200'de yalnızca
pencerede çalışıyordu; artık tam ekran da çalışıyor).

| Sürüm | Çözünürlük | Sakin | Dövüş |
|---|---|---|---|
| MiniGL `jasp` | 640x480 | **21,8 fps** (36,2 ms) | **20,0 fps** (40,4 ms) |
| MiniGL `jasp` | 800x600 | **21,3 fps** (37,5 ms) | **19,6 fps** (41,3 ms) |
| Vulkan `jasp_vk` | 640x480 | **21,5 fps** (35,8 ms) | **19,9 fps** (39,6 ms) |
| Vulkan `jasp_vk` | 800x600 | **20,6 fps** (38,0 ms) | **19,2 fps** (41,5 ms) |

### WinUAE ve QuarkTex NG

- Makine: WinUAE 6.1 beta, 68060 ve JIT, AMD Ryzen 9 7900, NVIDIA GeForce RTX 5070.
- İki sürüm de tam ekranda ve çimen açık ölçüldü.
- Vulkan, A1200 ayarlarıyla çalıştı: MSAA, aniso, bloom ve stencil kapalı.

| Çözünürlük | MiniGL sakin | MiniGL dövüş | Vulkan sakin | Vulkan dövüş |
|---|---|---|---|---|
| 640x480 | **75 fps** (9,8 ms) | **59 fps** (12,5 ms) | **92 fps** (7,7 ms) | **73 fps** (10,6 ms) |
| 800x600 | **71 fps** (10,3 ms) | **61 fps** (12,5 ms) | **82 fps** (8,6 ms) | **70 fps** (10,8 ms) |
| 1024x768 | **70 fps** (10,5 ms) | **59 fps** (12,7 ms) | **80 fps** (8,6 ms) | **70 fps** (11,0 ms) |
| 1280x720 | **67 fps** (10,9 ms) | **58 fps** (13,2 ms) | **76 fps** (9,2 ms) | **60 fps** (12,6 ms) |
| 1920x1080 | **59 fps** (12,5 ms) | **53 fps** (14,6 ms) | **64 fps** (11,5 ms) | **55 fps** (14,2 ms) |

WinUAE'de bloklar kısa sürdü (2-8 saniye). Bu yüzden değerler birkaç fps
oynayabilir.

## Bundan sonrası: neden daha hızlı olmuyor?

0.1'den bu yana A1200'de yapılabilecek düzenlemelerin hepsini yaptık. Bu
düzenlemelerin listesi `CHANGES.md` dosyasındadır. Ölçümlerimize göre bu
noktadan sonra kayda değer bir kazanç elde edemiyoruz. Sınır artık kodun
kendisi değil, donanım.

**İşlemci (CPU).** A1200'deki kare süresinin çoğu 68k kodunda geçiyor. Oyun
mantığı, yapay zeka, çarpışma testleri, karakter iskeleti ve derisi, ses ve MP3
çözme bu kodun içinde. Raspberry Pi'nin ARM çekirdeği bu kodu Emu68 ile
çalıştırıyor. Grafik sürücüsünün (MiniGL ya da VulkanV3D) Pi tarafındaki işi
de aynı CPU'ya biniyor.

Sıcak noktaların hepsi profillendi ve hızlandırıldı. Geriye kalan iş, kare
başına onlarca küçük parçaya dağılmış durumda; her biri toplamın yüzde 1'inden
az. Son denemelerin çoğu ölçülebilir bir kazanç getirmedi ve geri alındı.

**Grafik işlemcisi (GPU).** V3D bir kareyi yaklaşık 23 ms'de çiziyor ve bu iş
CPU ile paralel yürüyor. 640x480'den 800x600'e geçince kare hızı yalnızca
0,5-1 fps düşüyor. Daha yüksek çözünürlüklerde sınırı V3D'nin dolum hızı
belirliyor.

**İki sürüm aynı sınıra takılıyor.** Vulkan sürümü, sürücü tarafında
MiniGL'den biraz daha az CPU harcıyor. Yine de iki sürüm de yaklaşık 20 fps'te
aynı sınıra dayanıyor.

**WinUAE'de** sınır 68k emülasyonu, yani PC'nin işlemcisi. Ekran kartı
1080p'de bile neredeyse boşta. Çözünürlük arttıkça düşüşün nedeni, kareyi
ekrana gönderme maliyeti.

Kısacası A1200'de oyun 640x480 ve 800x600'de ~20 fps ile oynanıyor. Bunun
üstü, daha hızlı bir CPU ya da GPU olmadan mümkün görünmüyor.

## Bilinen kısıtlar

- MiniGL'de gölge hacmi yok; yalnızca blob gölge var.
- Amiga klavyesi F10'da bittiği için PC'deki F11 ve F12 tuşları F7 ve F8'e
  taşındı. Fonksiyon tuşları `base/amiga.cfg` dosyasında atanır:
  - **F5** kare sayacını açar ve kapatır;
  - **F6** ekran görüntüsünü `base/screenshots` klasörüne kaydeder;
  - **F7** kayıt menüsünü açar;
  - **F8** hızlı kayıt yapar.
- İki MiniGL programını aynı anda çalıştırmayın.

## Lisans ve kaynak kod

Jedi Academy'nin motor ve oyun kodunu Raven Software ve Activision, GNU
General Public License sürüm 2 (GPL-2) ile yayımladı. Bu uyarlama OpenJK'ya
(<https://github.com/JACoders/OpenJK>) dayanır ve aynı lisansla dağıtılır.
Lisans metni `LICENSE.txt` dosyasındadır.

Bu uyarlamanın derleme betikleriyle birlikte tam kaynak kodu
<https://github.com/Sdursun/Jedi_Academy> adresindedir.

Bu paket özgün oyunun hiçbir verisini içermez: bölüm, model, doku, ses,
metin ya da yazı tipi yoktur. Kendi Jedi Academy kopyanız gerekir. Star Wars
ve Jedi Academy, Lucasfilm Ltd.'nin ticari markalarıdır. Bu uyarlamanın
Lucasfilm, Disney, Activision ya da Raven Software ile bir bağı yoktur ve
onların onayını taşımaz.

## Geri bildirim

Hataları, çökmeleri ve önerileri projenin GitHub sayfasına bildirin:
<https://github.com/Sdursun/Jedi_Academy>. Orada bir "issue" açın. Şunları
da yazın:

- makineniz: PiStorm/Emu68'li A1200 ya da WinUAE;
- sürüm: `jasp` ya da `jasp_vk`;
- varsa `base/qconsole.log` dosyası.
