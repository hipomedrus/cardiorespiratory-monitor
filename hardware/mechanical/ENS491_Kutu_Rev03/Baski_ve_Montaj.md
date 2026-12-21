# ENS491 / 617 dış kutu · Rev03

Bu prototip kutu, ENS491-MECH-001 Rev01 çizimindeki koordinat sistemini ve DXF’deki iki kart konturunu kullanır. Kutunun plastik dış zarfı 165,8 × 135,0 × 44,6 mm’dir. Vida başları bu ölçüye dahil değildir. DK alt yüzü tabanın baskı yüzeyinden 10,0 mm yukarıdadır.

## Baskı dosyaları

STL’ler milimetreyle ve baskı yönüne çevrilmiş olarak verildi. Dilimleyicide %100 ölçek kullanın.

| STL | Adet | Baskı yönü |
|---|---:|---|
| 01 Taban | 1 | Tabanın dış yüzü tablaya, ray ağızları yukarı |
| 02 Üst Kapak | 1 | Kapağın dış yüzü tablaya, hizalama tırnakları yukarı |
| 03–06 Raylı paneller | 1’er | Geniş düz yüzlerden biri tablaya |
| 07–08 Rocker ve PPG çerçeveleri | 1’er | Alt düz yüz tablaya, genişleyen açıklık yukarı |
| 09–10 Kör paneller | İhtiyaca göre | Geniş düz yüzlerden biri tablaya |

İlk uyum baskısı için başlangıç ayarı 0,4 mm nozül, 0,20 mm katman, dört duvar ve PETG’dir. Parçalar bu yönlerde destek gerektirmeyecek biçimde modellendi. Ray boşluğu her tarafta 0,22 mm’dir. Bir kör panelle kaymayı kontrol edin. Sıkıysa `fit_gap` değerini artırıp ilgili paneli yeniden üretin.

## EXT SUPPLY jumper payı

Sol iç duvar X = −16,0 mm konumuna alındı. Özel PCB’nin sol kenarı (X = 0) ile duvar arasında 16,0 mm net pay var. J202 / DK P21 bölgesindeki kablo bükülme hacmi FreeCAD’de referans olarak gösterilir. Dişi jumper takılıyken kablo kıvrımını ve J2 fiş başının girintiden erişimini numunede kontrol edin.

Rev01’den Rev02’ye geçişte yalnızca taban ve üst kapağın yeniden basılması gerekir. Sol taraftaki iki kapak vidası ile J2 panel yuvası duvarla birlikte taşındı.

## Montaj

1. DK’yi H1, H2, H5 ve H6’daki alt desteklere oturtun. Üst kartı takmadan önce dört M2,5 × 6 mm vidayla DK’yi sabitleyin. Plastik için vida pilotu nominal Ø2,05 mm’dir. Özel PCB, DK başlıklarına oturur. Altındaki üç destek noktasına gerekirse 0,5 mm yumuşak ped eklenebilir.
2. Yan panelleri üstten raylarına indirin. Şarj USB-C ön kenara, ECG arka kenara, J-Link (J2) sol kenara ve nRF USB (J3) DK kanadının ön kenarına gelir. J3 panelinde delik, sola yani özel PCB tarafına yakındır. Kör panellerin 24 mm ve 26 mm ölçüleri ray boğazının genişliğidir.
3. Kapağı hizalama tırnaklarıyla oturtun. Beş adet M3 × 8 mm 90° havşa başlı vida kullanın. Kapak geçiş deliği Ø3,35 mm, tabandaki pilot Ø2,55 mm’dir.
4. Rocker ve PPG çerçevelerinin her birini iki adet M2,5 × 6 mm düşük başlı vida ve küçük rondelayla kapağa bağlayın. Vidalar gevşekken çerçeveler X yönünde ±2 mm kayar. Çerçeveyi numuneye hizaladıktan sonra vidaları sıkın.

52 × 34 × 7,5 mm LiPo için özel PCB’nin arka çıkıntısı altında 54 × 35,2 mm taban alanı ve 10 mm serbest yükseklik ayrıldı. Kısa dayamalar bataryayı konumlandırır. +X ucu kablo çıkışı için açık bırakıldı. Bataryayı yerleştirirken kabloyu bu uca yönlendirin ve tabanda ince, sökülebilir bir sabitleme kullanın. 10 mm yükseklik hesabı 1 mm’lik taban sabitleme payını içerir. Kablo çıkış tarafını ve fiş hacmini numunede teyit edin.

Rev02’den Rev03’e geçişte sadece taban yeniden basılır.

## Açıklıkları ölçüyle güncelleme

| Parça | İlk baskıdaki açıklık | Değiştirilebilen ayar |
|---|---:|---|
| Şarj USB-C / TP4056 | 18,0 × 10,0 mm | Yatay merkez, DK alt yüzden Z, genişlik, yükseklik ve köşe yarıçapı |
| ECG | Ø12,5 mm | Yatay merkez, DK alt yüzden Z ve çap |
| DK J2 / J-Link | 16,5 × 9,0 mm | Yatay merkez, DK alt yüzden Z ve açıklık boyutu |
| DK J3 / nRF USB | 14,4 × 8,6 mm | Yatay merkez, DK alt yüzden Z ve açıklık boyutu |
| Rocker | 17,5 × 22,5 mm alt boğaz | Çerçevede X/Y ofseti ve açıklık boyutu, montajda ±2 mm X kaydırma |
| PPG / MAX30102 | 17,0 × 23,0 mm alt boğaz | Çerçevede X/Y ofseti ve açıklık boyutu, montajda ±2 mm X kaydırma |

- Yan panellerde `center`, ön ve arka yüzde çizimin X koordinatıdır. Sol yüzde çizimin Y koordinatıdır. `z_from_dk` referansı DK’nin alt yüzüdür. Ray geometrisini korumak için açıklığı `center`, `z_from_dk` ve ilgili boyutlarla düzenleyin.
- Üst çerçevelerde `opening_dx` ve `opening_dy` açıklığı çerçeveye göre kaydırır. `opening_width` ve `opening_height` alt boğazı, `flare_per_side` üstteki parmak erişimi için genişlemeyi belirler. Ardından sadece değişen STL’nin yeniden basılması yeterlidir.
- USB ve ECG açıklıkları için takılı modüldeki ağız merkeziyle birlikte eşleşen fişin plastik başını ve kablonun ilk bükümünü ölçün. Rocker’da hareket zarfını, PPG’de optik pencere merkezi ve temas yüksekliğini kontrol edin. İlk baskıdaki PPG açıklığı modüle erişim için geniştir. Nihai optik çerçeve gerçek modül ölçülerine göre boyutlandırılır.

`ENS491_Kutu_Ayarlari.json` dosyasını düzenleyip FreeCAD’de **Dosya → Aç** ile `ENS491_Kutu_Olustur.FCMacro` dosyasını açın ve **Makro → Makroyu çalıştır** komutunu verin. Dosya seçici açılırsa düzenlediğiniz JSON’u seçin. Makro, JSON’daki bağıl yoldan DXF’yi okuyup FCStd ve STL’leri üretir. Paket klasör yapısı iki kaynak arasındaki yolu korur.

## Doğrulama kapsamı

DXF kart konturları, montaj delikleri, CR2032 tutucusu için nominal hacim, panel kayma sınırları ve ray takma hareketi CAD’de kontrol edildi. STL ağları kapalıdır. Numune montajında DK deliklerinin fiziksel hizası, bağlantı elemanı uyumu, fiş erişimi, rocker hareketi ve optik sensör yüksekliği doğrulanacaktır.
