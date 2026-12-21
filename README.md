# Cardiorespiratory Monitor · ENS491 Dual

nRF52840 DK / NCS v3.4.1 · ADS1292R v0.8 + MAX30102 M7 · Tezgâh ve simülatör sürümü

Tek BLE bağlantısı iki ham akışı eşzamanlı taşır. PC tarafı ham kayıtları saklar ve istenirse aynı verileri yerel WebSocket veya NDJSON ile dışarı verir. Prototipin ilk birleşik sürüm adayıdır. Fiziksel kart üzerinde eşzamanlı çalışma ve elektriksel güvenlik doğrulaması bekliyor.

**İnsana bağlamayın.** Tüm adımlar elektrotlar bir kişiye bağlı olmadan uygulanır. Tezgâhta batarya ve BLE kullanın. USB, şarj, programlayıcı ve harici ölçüm bağlantılarını ayırın. Isınma, kapanış hatası veya beklenmeyen güç davranışı varsa bataryayı fiziksel olarak ayırın. Multimetre ön kontrolleri hasta akımı ve tek hata değerlendirmesini karşılamaz. İnsan katılımlı araştırmadan önce danışman, yetkin elektriksel güvenlik laboratuvarı ve üniversitenin araştırma etik kuruluyla süreci tamamlayın.

## Donanım ve üretim

Rev B kartı, ADS1292R ve MAX30102'yi nRF52840 DK üzerinde birleştirir.

![Rev B PCB](docs/images/pcb.png)

- [KiCad 10 projesi](hardware/CardiorespiratoryMonitor_PCB_RevB.kicad_pro) ve [18 Aralık ana şema PDF'i](docs/schematic_18122026.pdf)
- [ADS1292R prototip adaptörü](hardware/ADS1292R_Prototype_Adapter.kicad_sch)
- [Rev B Gerber, BOM ve CPL](hardware/JLCPCB) ve [montaj belgeleri](hardware/Montaj)
- [Rev 03 kutu tasarımı, STL ve montaj kılavuzu](hardware/mechanical/ENS491_Kutu_Rev03)

Bu depodaki birleşik yazılım, yereldeki `ENS491_Dual_v1.0.0-rc2` klasöründen alınmıştır. Kaynak başlığı ve önceki doğrulama kaydı sürümü `1.0.0-rc1` olarak adlandırıyor.

## 1 · Donanım olmadan çalıştırma

Linux, Python 3.11 veya üzeri önerilir. Proje kökünde çalışın. Eski .venv klasörünü taşımayın.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r pc/requirements.txt
.venv/bin/python pc/monitor.py --demo --seconds 60 --debug --ws 8765
```

Ayrı terminallerde, yine proje kökünden aşağıdaki istemcileri çalıştırabilirsiniz. Grafik istemcisi için masaüstü grafik arka ucu gerekir.

```bash
.venv/bin/python pc/scope.py
.venv/bin/python pc/windows.py --seconds 5
```

Demo, iki sinüs ve seçili test modunun çıktısını üretir. Veri kaynağı her mesajda synthetic olarak görünür. Fizyolojik performans değerlendirmesinde veya model eğitimi için kullanmayın. Normal bağlantı kurulamazsa uygulama otomatik olarak demo verisine geçmez.

## 2 · Derleme ve programlama

NCS v3.4.1 terminalinde, kart shield'dan ayrılmışken çalışın. J202–P21 besleme kablosu, Li-Po, elektrotlar ve diğer harici bağlantılar ayrılmalı. Flash sırasında yalnız programlama USB'sini takın.

```bash
bash firmware/run.sh build
bash firmware/run.sh flash
```

Gerekirse ikinci argüman olarak West çalışma dizinini verin. Betik seri numarası ve FLASH onayı sorar. nrf52840dk/nrf52840 hedefi temiz derlenir. Yükledikten sonra USB'yi çıkarın. Güç kapalıyken shield ve J202–P21 bağlantısını eski doğrulanmış haliyle kurun. DK ayarları SW8 ON, SW9 VDD, SW10 OFF, SW6 DEFAULT. Gücü bataryadan verin.

## 3 · İlk fiziksel doğrulama

1. MAX30102 üzerinde iletken olmayan beyaz kart kullanın. Optik modülü ve kabloları sabitleyin. EKG jakı çıkarılmış olsun. Dahili testte her iki ADS kanalı kare dalgaya bağlı, RLD kapalıdır.
2. İlk komutu çalıştırın. Cihaz adı ENS491_DUAL_1. İşletim sistemindeki eşleştirme istemini doğrulayın. Debug çıktısını ve summary.json dosyasını kontrol edin.
3. Gücü kapatın. Önceki 10A testindeki gibi yalnız RA, LA, RL klipslerini birbirine bağlayın. GND'ye veya kişiye bağlamayın. Gücü verip ikinci komutu çalıştırın. Bu test optik LED'ler ve BLE çalışırken EKG gürültüsünü ölçer.

```bash
.venv/bin/python pc/monitor.py --mode selftest --seconds 15 --debug --ws 8765
.venv/bin/python pc/monitor.py --mode short --seconds 60 --debug --ws 8765
```

4. İki test de başarılıysa kısa devre düzeneğiyle önce 180 saniye çalıştırın. 60 saniyeden uzun süre sıralama, ısınma ve aktarım hatası kontrollerini tekrarlayın. İkinci bir turda BLE kesintisi, yeniden bağlanma ve BUTTON1 durdurmayı test edin. Kesinti denemesinde REVIEW ve kısmi kayıt beklenir. Çalışma sırasında güç kesmeyin, beklenmeyen davranışta fiziksel gücü kesin.
5. Dış sinyal tezgâhında önceki 9B/10B gerilim bölücüsünü veya bir EKG simülatörünü kullanabilirsiniz. stream modunda +1.61 mV basamağı veya simülatör sinyalini CH2 üzerinde izleyin. stream modunun otomatik kontrolleri dalga şeklinin klinik doğruluğunu değerlendirmez.

```bash
.venv/bin/python pc/monitor.py --mode stream --seconds 180 --debug --ws 8765
.venv/bin/python pc/monitor.py --manual --debug --ws 8765
```

## 4 · Kontroller

| Öğe | İşlev |
|---|---|
| LED1, P0.13 | Bağlantısızken kısa aralıklı flaş, BLE bağlıyken sabit. Şifreleme ve abonelik durumunu PC doğrular. |
| LED2, P0.14 | Beklemede sönük, seçili selftest için kısa flaş. Başlangıç/kapanışta 2 Hz, stream/short kaydında sabit, selftest kaydında 1 Hz, hatada 4 Hz. |
| BUTTON1, P0.11 | Abone olmuş alıcı ile kaydı başlatır veya durdurur. PC'nin --manual seçeneği başlatma için düğmeyi bekler. |
| BUTTON2, P0.12 | Beklemede stream/selftest seçimini değiştirir. Kaydın içinde olay işareti (marker) koyar. |
| Ctrl+C | PC'den STOP ister ve son sayaçları okur. Özet yazılana kadar bekleyin. |

Düğmeler yaklaşık 40 ms kararlı basış bekler. Her alıcı çalıştırması bir oturumdur. Tekrar başlatmak için alıcıyı tekrar açın. BUTTON2 işaretleri yaklaşık saniyede bir okunan son zaman damgası ve toplam sayı ile izlenir. İki sorgu arasında birden çok işaret varsa yalnız sonuncunun zamanı bilinir, missed sayısı bunu gösterir. Açılıştaki kısa LED yanıp sönmesi tıbbi alarm işlevi taşımaz.

## 5 · Kayıt ve izleme

- --mode stream ile iki sensör çalışır. Süre verilmezse STOP'a kadar devam eder. Dosya boyutunu ve pil durumunu izleyin. --seconds PC tarafında cihaz zamanına göre durdurma ister, örnek sayısı tam sabit değildir.
- --mode selftest her iki ADS kanalına dahili test kaynağı bağlar. MAX normal akışı sürdürür. --mode short dış CH2'de fiziksel kısa devre bekler. CH1 iç kısa devre kontrolüdür. Lead-off ve solunum eksitasyonu kapalıdır.
- --debug yalnız ek telemetriyi terminale yazar. Standart modlarda ham veriyi değiştirmez. --pa 0x0A gibi bir değerle ışık akım kodu düşürülebilir. 1–25 aralığı, varsayılan 0x19. Fiziksel düğmeyle başlangıçta 0x19.
- --ws 8765 aynı makinedeki istemcilere yayın yapar. --ndjson çıktıyı stdout'a yönlendirir, terminal mesajları stderr'dedir. PC köprüsü kullanılırken ikinci bir BLE bağlantısı açmayın.
- pc/scope.py --filtered ile yalnız ekranda birinci dereceden yaklaşık 0.5–40 Hz bant sınırlaması uygulanır. Geçişlerde faz kayması ve başlangıç etkileri oluşur. Kaydedilen ve dışarı aktarılan değerler daima hamdır.
- captures/ altındaki her oturumda ecg.csv, ppg.csv, events.ndjson ve summary.json oluşur. Sonuçların taşınacağı klasör --output ile seçilir. CSV dosyaları periyodik olarak diske verilir. Ani güç veya süreç kesintisinde son blok ve kapanış özeti eksik kalabilir. Kayıt klasöründe yerel erişimi sınırlandırın, kayıtlar disk üzerinde ayrıca şifrelenmez.
- Başarısızlıkta durum kodu 1 ve REVIEW beklenir. engineering_pass yalnız o modun tanımlı mühendislik kontrollerini kapsar. shutdown_ok=1, yazılımın sensörleri kapatma adımlarının sonucudur. Hasta güvenliği onayı vermez.

[Debug kontrol listesi](docs/DEBUG.md) · [BLE ve uygulama sözleşmesi](docs/INTEGRATION.md) · [Doğrulama kapsamı](docs/TESTS.md)
