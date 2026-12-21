# Kaan için entegrasyon sözleşmesi · ens491.dual.v1

## PC köprüsü ve dashboard

Python 3.11+ ile depo kökünden `.venv/bin/python pc/monitor.py --demo --seconds 120 --ws 8765 --origin http://localhost:5173` çalıştırın. Test uygulamasında gerçek tarayıcı origin'ini port dahil yazın. WebSocket yalnız 127.0.0.1'de dinler. Tarayıcıda açık izin listesi zorunludur. Origin göndermeyen yerel süreçler erişebilir. Aynı bilgisayarda güvenilen istemciler kullanın. Kimlik doğrulanmış uzak sunucu işlevi yoktur. Birden çok yerel istemci aynı anda bağlanabilir. Yayını yalnız okumak mümkündür.

```javascript
const stream = new WebSocket("ws://127.0.0.1:8765");
stream.onmessage = ({data}) => {
  const m = JSON.parse(data);
  if (m.schema !== "ens491.dual.v1") return;
  if (m.type === "meta") console.log(m.run, m.source, m.fields);
  if (m.type === "ecg") {
    for (const [seq,tUs,status,ch1,ch2,controlMv,ecgMv] of m.rows) {
      // Kanal 2, x = tUs / 1e6. Kendi grafik tamponunuza ekleyin.
    }
  }
  if (m.type === "ppg") {
    for (const [seq,tUs,red,ir] of m.rows) {
      // İki optik kanal aynı kaydın alanlarıdır.
    }
  }
  if (m.type === "marker") console.log(m.number, m.t_us, m.missed);
  if (m.type === "status") console.log(m.status.state, m.device);
  if (m.type === "end") console.log(m.summary.checks, m.summary.warnings);
};
```

PC köprüsü çalışırken aynı DK'ye ayrıca BLE bağlantısı açmayın. Yerel Python tüketicisi için `pc/windows.py` örneğine bakın. Alt süreçte `--ndjson` seçeneğiyle aynı iletileri satır satır stdout üzerinden de alabilirsiniz. stderr loglarını ayrı tutun. Yavaş stdout tüketicisi alımı geciktirebilir. WebSocket kuyruğunda 100 ileti birikirse ilgili istemcinin bağlantısı 1013 ile kesilir. Yeniden bağlanınca geçmiş paket gönderilmez.

### Olaylar ve kalite

Tüm mesajlar schema, run (PC oturumu UUID), source (synthetic veya bench) ve type içerir. İlk meta ve mod belli olduğunda yenilenen meta aynı run içindedir. session cihazın RAM sayacıdır ve yeniden başlatmada sıfırlanır. Kalıcı anahtar olarak run + type + seq kullanın. Uzun bir kayıtta EKG ve PPG aynı seq değerini paylaşabilir.

| type | İçerik |
|---|---|
| meta | fields, nominal_sps, ecg_scale_mv_per_count, mode, clinical_use=false. manual başında pending olabilir. |
| ecg | rows içinde [seq, t_us, status, ch1_raw, ch2_raw, ch1_mv, ch2_mv]. Dış EKG değeri ch2_mv = LA−RA. status 24 bit tam sayı. |
| ppg | rows içinde [seq, t_us, red, ir]. Her optik değer işaretsiz 18 bit ADC sayımı. |
| status | Yaklaşık 1 Hz cihaz telemetrisi, geçici alım sayaçları. Geçici değerlerde BLE paketleri henüz yolda olabilir. |
| marker | BUTTON2 sayacı, son işaret zamanı ve birleştirilmiş önceki işaret sayısı. |
| end | summary.json ile aynı sonuç. Kapanış veya bağ kaybı varsa error alanını kontrol edin. |

Veri paketleri ayrıca session, mode ve gap_before taşır. Örnekleri sıra numarasıyla kontrol edin. Paketler arası boşlukta çizgiyi kesin. Farklı akışlarda geliş sırası zaman sırasını temsil etmez. Zaman ekseni cihaz oturumu başlangıcına göre µs cinsindendir. UTC değildir. MCU'nun ortak tik sayacı kullanılır. ADS için DRDY kesme zamanı, PPG için FIFO'dan okuma bitişi kaydedilir. Optik modülün ayrı örnekleme saati ve FIFO gecikmesi vardır. Hassas atım geçiş süresi veya mutlak tek yön gecikme ölçümü için kalibre edilmemiştir.

### Analiz hattı

`pc/windows.py` iki akışta da tamamlanmış [başlangıç, bitiş) pencerelerini üretir. İlk pencere her iki kanalın da bulunduğu ilk zamandan başlar. Örnek sayısı sabitlenmez. Akışların sonundaki eksik pencere atılır. 5 saniyede yaklaşık 2500 EKG ve 500 PPG satırı beklenir. RED, IR ve EKG ayrı diziler olarak korunur. Yeniden örnekleme yapılacaksa gerçek t_us değerlerini kullanın. Optik örnekleri beş kez çoğaltmak zaman eşlemesi sağlamaz.

Örnek tüketicide flags alanı kesinti ve test kaynağı uyarılarını içerir. Donanım sayaçları birikimlidir. Son telemetri gecikmiş olabilir, kapanış özetini de denetleyin. synthetic, selftest, short, eksik sıra, zaman hatası, doygunluk veya kötü sinyal içeren pencereleri fizyolojik yorumdan çıkarın. Kalite göstergeleri klinik uygunluk veya ölçüm doğruluğu sağlamaz. Ölçüm için doğrulanmış SpO₂, nabız, solunum ve triyaj skoru üretilmez. PC ve kart üstünde AI modeli yoktur.

## Doğrudan BLE / GATT

Cihaz ENS491_DUAL_1. UUID biçimi `491d000N-4912-4d31-8000-000000000001`.

| N | Özellik | İşlem |
|---|---|---|
| 1 | Hizmet | Keşif |
| 2 | Control | Write with response, şifreli |
| 3 | Status | Read, 20 bayt |
| 4 | Data | Notify, şifreli CCC |
| 5 | Stats | Read, 132 bayt, gerekirse ATT Read Blob, şifreli |

Tek merkez. Şifreleme L2, kalıcı bonding kapalı. Just Works eşleştirmesi karşı taraf kimliğini doğrulamaz. Tanımlanabilir sağlık verisi taşımak için kimlik doğrulaması, erişim denetimi, saklama ve gizlilik tasarımını ayrıca tamamlayın. MTU ≥100, önerilen 247. Bağlanın, şifrelemeyi ve MTU'yu bekleyin, Data bildirimlerini açın, Status.readiness=0 olduğunda başlatın. Status ve Stats için periyodik okuma kullanın.

- START = 01 MODE PA, üç bayt. MODE 00 stream, 01 selftest, 02 short. PA 01–19 hex, varsayılan 19. STOP = 02, tek bayt. Örnek stream için `01 00 19`.
- Status Python struct `<BBBBIHBBII` sırasıyla v=1, state, mode, error, session, MTU, PA, readiness, ecg_n, ppg_n. Durum kodları 0 idle, 1 starting, 2 running, 3 stopping, 4 done, 5 error. Hata ve hazırlık kodları pc/protocol.py FAULTS dizisinin indeksleridir.
- Data başlığı `<BBII` (10 bayt) sırasıyla 0x11 EKG veya 0x12 PPG, örnek sayısı, session, first_seq. Her akış 1'den başlar. Kayıtlar sıralı ve sabit boyuttadır. Tam paket uzunluğu 10 + count × kayıt boyutudur. Yanlış uzunluğu reddedin.
- EKG kaydı 17 bayt. uint64 LE t_us + 3 bayt BE status + 3 bayt BE işaretli CH1 + 3 bayt BE işaretli CH2. İki'nin tümleyeni. mV = raw × 2420 / (6 × 8388607). Vref nominal 2.42 V. Dış modda CH1 iç kısa devre kontrolüdür.
- PPG kaydı 14 bayt. uint64 LE t_us + 3 bayt BE RED + 3 bayt BE IR. Her biri 0x3FFFF ile maskelenir.
- Stats `<33I` sırasıyla session, ecg_n, ppg_n, ecg_tx, ppg_tx, ecg_crc, ppg_crc, drdy, stale, bad_status, queue_drop, tx_drop, queue_peak, irq, irq_timeout, overflow, alc, red_clip, ir_clip, ecg_clip, max_pending, max_gap_ms, pre_power, ads_id, max_id, resp1, resp2, rld, shutdown_ok, marks, mark_lo, mark_hi, adc_max_us. İşaret zamanı mark_lo + 2^32 × mark_hi.
- CRC-32 her akışta sıfırdan başlayarak `zlib.crc32(packet[10:], previous)` ile güncellenir. Ham baytlara uygulanır. STOP sonrası durum done/error olduğunda son bildirimleri tüketin ve nihai Stats'ı okuyun. CRC ve sıra kontrolünü birlikte yapın. Kayıp paketlerin yeniden iletimi veya cihaz içi kayıt yoktur.

Paketleri çözmek için bağımsız `pc/protocol.py` içindeki decode, parse_status ve parse_stats fonksiyonlarını doğrudan içe aktarabilirsiniz.
