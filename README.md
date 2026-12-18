# GFondoten

Google Fotoğraflar için, içeriklerinizin eksik bilgilerini; takeouttaki maddeleri kullanarak, içeriklerine tamamlar ve bu sayede içeriklerinizi eksiksiz şekilde tekrar google fotoğraflara kusursuzca geri yükleyebilirsiniz.

Google Takeout, medyanın yanına `.supplemental-metadata.json` (veya `.json`) dosyaları bırakır; çekim tarihi ve GPS bilgisi bu JSON'larda durur. Google Fotoğraflar geri yüklemede bu yan dosyaları okumaz, tarihi/GPS'i medyanın kendi içinden okur. GFondoten JSON'lardaki bilgileri medya dosyasının içine (EXIF/MP4) gömer, JSON'ları ayrı bir dizin ağacına taşır ve klasör geri yüklemeye hazır hale gelir.

## Ne yapar

- Takeout'un bozduğu JSON adlarını çözer: `ad.jpg.supplemental-metadata.json`, `ad(1).jpg.json`, `ad-düzenlendi.jpg.supplemental-metadata.json` ve `title` alanı dosya adıyla eşleşen varyantlar.
- **Tarih**: EXIF `DateTimeOriginal` (0x9003), `DateTimeDigitized` (0x9004), `OffsetTime` (0x9011), `OffsetTimeDigitized` (0x9012). Dosyada tarih varsa ve JSON'daki tarihle çelişiyorsa düzeltir, tutarlıysa dokunmaz.
- **GPS**: JSON'da `geoData` varsa EXIF GPS IFD (0x8825) yazılır (enlem/boylam/irtifa, RATIONAL biçiminde). Mevcut geçerli GPS verisi korunur.
- **MP4/MOV**: `mvhd` / `tkhd` / `mdhd` creation_time alanları güncellenir.
- **PNG**: `eXIf` chunk yazılır (CRC yeniden hesaplanır). **WebP**: `EXIF` chunk yazılır; VP8X başlığı yoksa eklenir.
- JSON'da tarih yoksa MP4 `udta` içindeki Android kayıt zamanı (`creationDate`, `videoIndex`, `isRecord`, `appRecord`) kullanılır. O da yoksa dosya `Tarih eksik` olarak raporlanır.
- **Yerinde yazım**: dosya kopyalanmaz, inode korunur. `fallocate(KEEP_SIZE)` + `pwrite`, yazılan her blok geri okunup bit bazında (AVX2) doğrulanır, `fsync` edilir. `flock` + inode/ctime doğrulaması ile aynı dosyaya eşzamanlı erişim engellenir.
- **JSON ayırma**: `--ayir` modunda veya kök yol `Google Fotoğraflar` / `Google Photos` içeriyorsa JSON'lar `Google Fotoğraflar JSON/<aynı dizin ağacı>` altına taşınır (`renameat2(RENAME_NOREPLACE)`).
- Klasör ağacı seviye başına bir işçi thread ile taranır (512 KB yığın).

## Kullanım

```bash
./hazirla dizin                 # bilgileri göm, JSON'ları ayır
./hazirla --kontrol dizin       # sadece raporla, hiçbir dosyaya yazma
./hazirla --ayir dizin          # sadece JSON'ları ayrı dizin ağacına taşı
```

Rapor `stderr`'e yazılır: `medya= eşleşen= düzenlenmiş= GPS= medyasız= tarih_yok= tarih_var= farklı= yazılan= hata=`.

| Çıkış kodu | Anlamı |
| --- | --- |
| 0 | Tamamlandı |
| 1 | Bir veya daha fazla dosyada hata |
| 2 | Kullanım hatası / geçersiz dizin |
| 3 | Tarihi belirlenemeyen dosya var (`Tarih eksik`) |

## İndirme

Derlenmiş statik ikili: [Releases](../../releases) sayfasındaki `hazirla-linux-x86_64`.

```bash
chmod +x hazirla-linux-x86_64
./hazirla-linux-x86_64 --kontrol "/yol/Google Fotoğraflar"
```

Gereksinim: x86-64 Linux çekirdeği (`fallocate`, `renameat2`, `/proc/self/fd`) ve AVX2 destekli işlemci (Haswell ve sonrası). macOS/Windows için ikili yoktur; araç Linux'a özgü sistem çağrıları kullanır.

## Derleme

```bash
make            # ./hazirla (dinamik)
make statik     # ./hazirla (statik, tek dosya)
make test       # bits_test + gps_test
```

Elle:

```bash
gcc -O3 -mavx2 -static -o hazirla kaynak/hazirla.c -lpthread
```

Gereksinimler: Linux (`fallocate`, `renameat2`, `/proc/self/fd`), x86-64 + AVX2, glibc. `verify.c` testi ek olarak `libexif` ve `libavformat` ister.

## Yol haritası

- [ ] uçtan uca tamamlanma süresi ultra düşük sürelere düşürülecek, çalışma hızı ultra hızlı hızlara çıkarılacak.
- [ ] Hedef,1tb klasörde (olabildiğince sınırları zorlayan fazla sayıda dosya) <=30sn uçtan uca tamamlanma süresi elde etmek.
- [ ] Linux aarch64 ikilisi (AVX2 karşılaştırma bloğu NEON'a çevrilecek).
- [ ] macOS ikilisi (`fallocate` yerine `fcntl`, `renameat2` yerine `renamex_np`).
- [ ] Windows portu.

## Mevcut durum

Ölçümler Ryzen 5 3600 - Gen3 DRAM'li NVMe SSD - btrfs dosya sistemi - Linux 6.12.69-2-cachyos-lts-lto (CachyOS, LTO, clang 21.1.6) çekirdeği - performans güç tüketimi ayarlı ortamda ölçülmüştür.

- 1.3 MB bellek tüketimi.
- 50 GB klasörde (5000 küsür dosya) 25 sn sürdü komutun uçtan uca tamamlanması.
- 106 GB klasörde (12 bin küsür dosya) 1 dk 50 sn sürdü komutun uçtan uca tamamlanması.
