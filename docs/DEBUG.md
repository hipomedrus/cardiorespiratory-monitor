# Tezgâh doğrulaması

## Terminal ve summary.json

| Alan | Beklenen / yorum |
|---|---|
| state, error | starting → running → stopping → done, ok. Kısa ara durumlar sorgular arasında kaybolabilir. |
| ads_id / max_id | 0x73 / 0x15. JSON içinde 115 / 21. |
| resp1 / resp2 / rld | 02 / 03 / 2C. Selftest için RLD 00. Bunlar yapılandırma sırasında geri okunan değerlerdir. |
| mtu | Tercihen 247. En az 100 gerekir. |
| ecg / ppg | Nominal 500 / 100 SPS. ±%5 tarama. M7'deki gibi optik ilk 20 FIFO kaydı atılır. 60 s isteğinde yaklaşık 30 bin ve 6 bin örnek beklenir. |
| drdy / ecg_n | Başlangıçtan itibaren kesme sayısı ve okunan kareler. STOP sırasında bir son kesme işlenmeden kalabilir. |
| stale / bad_status / queue_drop / tx_drop / overflow | Her biri 0. Bunlardan biri gerçekleşirse firmware oturumu sonlandırır. |
| ecg_crc / ppg_crc | İlgili akışın CRC-32 değeri PC ile aynı olmalı. Her akışta n = tx = alınan satır sayısı. |
| irq / irq_timeout | IRQ artmalı, timeout 0 olmalı. MAX bir kesmede birden çok kayıt verebilir. |
| queue_peak | 768 öğelik gönderim kuyruğunun gözlenen en yüksek doluluğu. Sürekli artıyorsa bağlantı kapasitesini inceleyin. |
| adc_max_us | DRDY kesme işleyicisinden SPI okuması sonuna kadar gözlenen en uzun süre. 2000 µs veya üstü durdurur. |
| max_gap_ms / max_pending | FIFO kontrol aralığı ve bir seferde bekleyen optik örnekler. 250 ms üzerinde işleme boşluğu, halka tampon durumunu belirsizleştirir ve kaydı durdurur. |
| pre_power | MAX başlatılmadan önce temizlenen güç bayrakları. Aktifken yeni güç bayrağı max_power_reset ile durdurur. |
| alc / red_clip / ir_clip / ecg_clip | Ortam ışığı taşması veya sayısal sınıra yakın örnekler. Beklenti 0. RED ve IR ≥249036 sayım, EKG CH2 yaklaşık %98 tam ölçek. |
| missing / out_of_order / time_errors | 0. Her akış kendi sırasına göre incelenir. |
| long_intervals | EKG >3.5 ms, PPG >25 ms. FIFO okuma zamanı dalgalanabilir. Uyarı tek başına veri kaybını kanıtlamaz. |
| shutdown_ok | Kapanış sonrasında 1. Çalışırken 0 normal. Son durumda 0 veya bilinmiyorsa gücü kesin ve inceleyin. |

## Analog kontroller

- **selftest** için en az 5 saniye. CH2'nin yaklaşık ±1.008 mV ve 1 Hz değerleri aranır. İki platoda ayrı ayrı %35'ten fazla örnek ve yaklaşık 1 Hz yükselen kenar sayısı gerekir. Çıktıda CH1 de denetlenebilir. Bu dahili üretici kabloyu sınamaz.
- **short** için fiziksel klipsler birleşmişken CH2 |ortalama| ≤500 µV, 0 < AC RMS ≤10 µV, tepeden tepeye ≤80 µV. Tek sensörlü 10A referansı yaklaşık −10.14 µV ortalama ve 1.58 µV RMS idi. Optik LED darbeleri EKG gürültüsünü yükseltirse aynı düzeneği --pa 0x0A ile karşılaştırın. Ekrandaki filtre kapalı kalsın.
- **stream** için önce işaret ve ölçeği doğrulanmış bir tezgâh kaynağı kullanın. Beyaz yansıtıcıyla RED ve IR sayımlarının değiştiğini, tepeye dayanmadığını kontrol edin. Düz çizgi, ortam ışığı, hareket veya kötü temas hakkında tek başına otomatik karar vermeyin.
- **Sorun ayrımı** için kimlik yoksa kablo, besleme, pin ve ilgili sensörün tekil sürümünü kontrol edin. BLE kopması varsa Linux'ta ayrı bir terminalde `sudo btmon -w dual.btsnoop` ile yalnız tezgâh oturumu kaydedin. HCI kayıtları veri içerebilir. Paylaşmadan önce hassas bilgileri temizleyin. Eski bir GATT önbelleği varsa doğru cihazı kaldırıp yeniden bağlanın. Eşleştirme istemi için Linux Bluetooth ajanı açık olmalı. Şifreleme zaman aşımında --pair ile işletim sisteminden eşleştirme isteyin.
- **Test sınırı** olarak BLE kopunca yeniden kayıt kendiliğinden başlamaz. STOP, kayıp ve cihaz hatasında yazılım START'ı düşürür, ADS'yi reset durumuna alır, MAX'ı shutdown yapar ve LED akımlarını sıfırlamayı dener. Fiziksel arıza veya firmware kilitlenmesi halinde bu adımlar garanti edilemez. Açık kart, şarj girişi ve elektrotlarla insan deneyi yapmayın.
