# Üçüncü taraf bileşenler

Fenpo Cast'in alıcı çekirdeği aşağıdaki açık kaynak projelerden gelir. Kaynakları `app/src/main/cpp/third_party/` altında, kendi lisans dosyalarıyla birlikte durur. Uygulamanın tamamı GPLv3 ile dağıtılır (`LICENSE`).

| Bileşen | Sürüm | Lisans | Ne için |
|---|---|---|---|
| [UxPlay](https://github.com/FDH2/UxPlay) `lib/` | `4e95a9ec` (16 Ekim 2026) | GPLv3 (çoğu dosya LGPL 2.1+, `playfair/` GPLv3, `llhttp/` MIT) | Alıcı protokolü: RAOP/AirPlay oturumu, eşleşme, FairPlay el sıkışması, yansıtma akışının şifresini çözme, HLS video aktarımı |
| [BoringSSL](https://boringssl.googlesource.com/boringssl) | `890a85a2` (git alt modülü) | Apache 2.0 / ISC / OpenSSL | UxPlay'in kullandığı libcrypto API'si (EVP, BN, AES, SHA). Statik bağlanır |
| [libplist](https://github.com/libimobiledevice/libplist) | `fe3dc34d` | LGPL 2.1+ | İkili ve XML property list okuma/yazma |
| [Apple ALAC](https://github.com/macosforge/alac) `codec/` (yalnız çözücü) | `c38887c5` | Apache 2.0 | Müzik akışındaki ALAC sesini çözme |

Java/Kotlin tarafındaki AndroidX, Compose for TV ve Media3 kütüphaneleri Apache 2.0 lisanslıdır ve Gradle ile gelir.

## Yerelde yapılan değişiklikler

Bunların dışındaki dosyalar upstream ile aynıdır; güncellerken bu liste yeniden uygulanır.

- **UxPlay `lib/`**
  - `CMakeLists.txt`, `dns_sd/`, `mdnsd/`, `playfair/CMakeLists.txt`, `llhttp/CMakeLists.txt` kaldırıldı. Derleme `app/src/main/cpp/CMakeLists.txt` ile yapılıyor; hizmet duyurusu `receiver/dnssd_android.c` üzerinden Android'in NsdManager'ına gidiyor.
  - `crypto.c` `pk_to_base64()`: BoringSSL'de `BIO_f_base64()` olmadığı için `EVP_EncodeBlock()` kullanılıyor (çıktı aynı).
  - `httpd.c`: ters (PTTH) kanaldaki her yeni mesaj için `http_request_is_reverse()` yerine `http_request_set_reverse()` çağrılıyor. Upstream'de bu satır yalnız okuma yaptığı için iPhone'un ikinci cevabı istek gibi ayrıştırılıyor, `HPE_INVALID_METHOD` ile kanal kapanıyor ve YouTube'un oynatma listesi istekleri (FCUP) yarıda kalıyordu. Upstream'e bildirilmeli.
  - `fairplay_playfair.c` `fairplay_setup()`: istek baytı 14 (mod) 0–3 dışındaysa `-1` döner; `raop_handlers.h` buna 400 ile yanıt verir (FNP-TV-02).
  - `raop.c`, `raop_handlers.h`, `receiver.c`: her cihaz ilk isteğinde TV'de onaylatılır (SETUP ve HTTP oynatma uçları); reddedilen cihaz 403 ile bağlantıdan çıkarılır ve oynatma uçlarına erişemez. PIN açıkken oynatma uçları yalnız PIN'i giren IP'den kabul edilir, diğerlerine 401 (FNP-TV-03). Onay JNI üzerinden `onClientRequest` (Z dönüşlü) ile alınır.
  - `raop_handlers.h`, `raop.c`: rastgele PIN'de yanlış denemeler de sayılır; kilit IP başına tutulur (8 girişli tablo): 3 yanlıştan sonra 60 sn boyunca o IP'nin PIN denemesi denetlenmez (FNP-TV-04).
  - `pairing.c`: dijest karşılaştırması `CRYPTO_memcmp` ile sabit zamanlı (FNP-TV-04).
  - `raop_rtp_mirror.c`: yansıtma yükü en çok 8 MB; SPS/PPS/VPS boyutları yük uzunluğuna karşı denetleniyor (FNP-TV-05).
  - `pairing.c`, `raop_handlers.h`, `http_handlers.h`: digest alanları, nonce, deviceID, Content-Location, uuid ve playlistRemove için NULL denetimleri (FNP-TV-07).
  - `raop_handlers.h`: SETUP'ta `eiv` 16 bayt, `ekey` 72 bayt değilse 400 (FNP-TV-13).
  - `netutils.c/.h` (`netutils_same_host()`), `raop_rtp.c`, `raop_ntp.c`, `raop_rtp_mirror.c`: UDP denetim, veri ve NTP yanıtları ile yansıtma TCP bağlantısı yalnız RTSP oturumunun IP'sinden kabul edilir (FNP-TV-08).
  - Derleme `NDEBUG` olmadan (`CMakeLists.txt`: `-UNDEBUG`): ağdan gelen veriye bağlı assert'ler hata dönüşüne çevrildi (`airplay_video.c` set_* ve master playlist, `utils.c` `utils_strip_data_from_plist_xml`, `http_handlers.h` FCUP uzunluğu); kalanlar yalnız iç tutarlılık ve bellek ayırma denetimi (FNP-TV-06).
  - `airplay_video.c` `adjust_yt_condensed_playlist()`: her `strstr`/`strchr` sonucu denetleniyor, kopyalar yeni tampon sınırıyla sınırlı (FNP-TV-06).
  - `raop.c`: `X-Apple-Session-ID` karşılaştırması `assert` yerine NULL'a karşı korunuyor (FNP-TV-07).
  - `raop.c`: yerel HLS istekleri yalnız loopback adresinden kabul edilir (FNP-TV-10).
  - `http_request.c`: URL en çok 4 KB, başlık değeri 4 KB, başlık sayısı 128, gövde 8 MB (FNP-TV-09).
  - `raop_handlers.h`, `http_handlers.h`: PIN ve Content-Location adresi günlüğe yazılmıyor (FNP-TV-11).
  - `http_handlers.h`, `airplay_video.c/.h`: aynı video yeniden gönderildiğinde saklanan kayıt, bütün medya oynatma listeleri inmişse kullanılıyor (`airplay_video_playlists_complete()`); yarım kalmış bir denemeden sonra oynatıcı inmemiş listeleri istiyordu.
- **libplist**: yalnız C kaynakları (`src/*.c`, `libcnary/`) ve `include/plist/plist.h` alındı; C++ sarmalayıcısı, araçlar ve testler alınmadı.
- **ALAC**: yalnız çözücü dosyaları alındı, kodlayıcı ve `convert-utility` alınmadı.
  - `ALACDecoder.cpp` `Decode()`: iki kısmi kare dalında (`ID_SCE`, `ID_CPE`) örnek sayısı çerçeve uzunluğuyla (352) sınırlandı (FNP-TV-01).

## Hukuki not

UxPlay'in `playfair/` klasörü (FairPlay el sıkışması) tersine mühendislikle yazılmıştır; UxPlay'in README'si hukuki durumunun belirsiz olduğunu söyler. Play Store'da aynı yöntemi kullanan alıcılar (AirScreen ve benzerleri) yıllardır yayında, ama bu bir güvence değildir.

"AirPlay" Apple'ın ticari markasıdır. Fenpo Cast'in arayüzünde ve mağaza metninde geçmez; kaynak kodda ve geliştirici dokümanlarında yalnız protokolü adlandırmak için geçer.
