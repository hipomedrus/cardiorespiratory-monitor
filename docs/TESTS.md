# Doğrulama kaydı · 1.0.0-rc1

## Kaynaklar

Kullanıcının working_testing_codes(1).zip paketindeki ENS491_ADS1292R_BLE_v0.8 ve ENS491_MAX30102_M7 kaynakları temel alındı. Arşivdeki derlemeler, eski kayıtlar, sanal ortamlar ve cihaz adresleri teslimata eklenmedi.

| Birim | Birleşik ayar |
|---|---|
| ADS | SPIM3 250 kHz, mode 1. P1.15 SCLK, P1.14 MISO, P1.13 MOSI, P1.12 CS, P1.10 DRDY, P1.08 START, P1.07 RESET. |
| MAX | TWIM1 100 kHz, adres 0x57. P0.30 SDA, P0.31 SCL, P1.05 INT. 18 bit, 411 µs, 4096 nA, PA 0x19. |
| DK | derlenmiş devicetree'de sw0/1 P0.11/12 ve led0/1 P0.13/14. Düşük seviyede aktif. SPI1 ve I2C0 kapalı. |
| Kaynak yönetimi | M7'de ADS'yi reset altında tutan bağımsız başlatma kaldırıldı. Ayrı EKG, PPG, BLE görevleri, MCU zaman tabanı, bağımsız sıra ve CRC. |

## Çalıştırılan testler

Python 3.12 ve GCC üzerinde `python3 -m unittest discover -s tests -v` ile 10 test çalıştırıldı. C kayıtları gerçek wire.h ile üretilip Python'da çözüldü. 100 ve 247 MTU, 32 bit sınırını geçmiş zamanlar, işaretli uç değerler, bozuk paket, kayıp sıra, CRC hatası, kısmi kayıt, sensör register yazma/okuma mantığı, STOP, işaretleme, bağlantı kopması, analiz pencereleri ve sahte BLE alıcısı kapsandı. host_mock.h hedef donanımın ve RTOS'un yalnız basit bir taklididir. Zephyr başlıkları, makroları, yapılandırma geçerliliği, görev zamanlaması ve radyo davranışı bu testlerle doğrulanamaz.

Ayrı deneylerde toplanmış 30000 kısa devre, 30000 basamak ve 6000 optik örnek v1 biçimine dönüştürüldü ve ham değerler, zamanlar, sıra numaraları doğrulandı. Testi özgün kayıtlarla tekrarlamak için `python3 tests/recode.py <eski_csv> ...` kullanılabilir. Bu kayıtların zaman eksenleri ayrı deneylere aittir.

8 saniyelik sentetik akışla yerel WebSocket sunucusu, grafik istemcisi (ekransız Agg) ve analiz istemcisi aynı anda çalıştırıldı. 4000 EKG, 780 optik kayıt kaydedildi. Tam 2 s pencerelerde 1000 EKG ve 200 PPG örneği görüldü. Gerçek BLE gecikmesi ölçülmedi.

## Depo güncellemesinde tekrarlanan kontroller

NCS v3.4.1 ile `nrf52840dk/nrf52840` hedefi temiz derlendi. 10 otomatik test ve 2 saniyelik sentetik ECG/PPG kaydı başarılı oldu. KiCad 10.0.9, Rev B kartında sıfır DRC ihlali, sıfır bağlantısız pad ve sıfır şema–PCB farkı bildirdi. ERC sonucu sıfır hata ve yedi uyarıydı.

## Fiziksel doğrulama

Bu depo güncellemesi sırasında kart programlama veya fiziksel BLE testi yapılmadı. Donanımda önce selftest, sonra short, daha sonra uzun kayıt, fiziksel kontrol, bağlantı kopması ve yeniden başlatma testlerini yürütün. Yeni protokolü yalnız v1 alıcısıyla kullanın. Eski test uygulamalarını ayrı tutun.

Ölçümlerin geçtiği tekil sürümlerdeki tıbbi güvenlik ön kontrolleri birleşik sistem için kullanım onayı sağlamaz. Elektrotlar kısa devreyken direnç üzerinde ölçülen çok düşük DC gerilimlerle hasta kaçak akımı veya tek hata davranışı belirlenemez.

- [Sabancı Üniversitesi MDBF araştırma etik kurul bilgisi](https://fens.sabanciuniv.edu/tr/surecler-faydali-bilgiler)
- [IEC 60601-1 genel kapsam](https://webstore.iec.ch/en/publication/67497)
- [Fluke Biomedical elektriksel güvenlik ve ölçüm ağı](https://a.flukebiomedical.com/Introduction_to_Electrical_Safety_Testing_-part_1)
