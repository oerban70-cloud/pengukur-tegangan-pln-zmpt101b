# Pengukur Tegangan PLN — ESP32 + ZMPT101B + LCD I2C

Tagihan listrikmu membengkak, padahal tegangan PLN di rumahmu tidak
stabil? Alat kecil ini mengukur tegangan PLN langsung dan menampilkannya
di LCD, supaya kamu tahu angkanya, bukan cuma menebak. Sensor ZMPT101B
mengubah tegangan PLN 220 volt AC menjadi sinyal kecil yang aman dibaca
ADC ESP32, lalu ESP32 menghitung nilai RMS-nya dan menampilkan tegangan
di LCD tiap setengah detik — lengkap dengan peringatan kalau angkanya di
luar batas wajar.

Video penjelasan (60 detik):
https://youtube.com/shorts/GoKdqrEmz7E

## PERINGATAN KESELAMATAN — BACA DULU

Tegangan PLN 220 volt AC BERBAHAYA dan bisa membunuh. Proyek ini HANYA
untuk yang sudah paham listrik AC.

- MATIKAN listrik PLN (cabut steker / turunkan MCB) saat merangkai kabel
  ke terminal L dan N sensor ZMPT101B.
- JANGAN PERNAH menyentuh terminal L/N, kabel PLN, atau bagian logam
  apa pun di sisi PLN saat listrik menyala.
- Setelah selesai, tutup semua bagian bertegangan dengan isolasi /
  kotak penutup sebelum alat dinyalakan.
- Trimpot kalibrasi ZMPT101B hanya diputar dengan obeng berisolasi;
  jangan sentuh PCB saat listrik menyala.

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, membaca ADC + menghitung RMS |
| ZMPT101B | Sensor tegangan AC (trafo + op-amp, output 0–3,3 V) |
| LCD 16x2 I2C (0x27) | Menampilkan tegangan, alamat I2C 0x27 |
| Adaptor USB 5V 2A | Catu daya ESP32 + LCD |
| Stopkontak PLN | Sumber 220V AC yang diukur |

## Wiring

| Dari | Ke |
|---|---|
| Stopkontak PLN L (fase) | ZMPT101B terminal L |
| Stopkontak PLN N (netral) | ZMPT101B terminal N |
| ZMPT101B VCC | ESP32 3V3 |
| ZMPT101B GND | GND |
| ZMPT101B OUT | ESP32 GPIO34 (ADC) |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | ESP32 VIN 5V |
| LCD GND | GND |
| Adaptor USB 5V | ESP32 VIN |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

Catatan: ZMPT101B dicatu 3V3 (bukan 5V) supaya keluarannya 0–3,3 volt
dan aman untuk ADC ESP32.

## Cara kerja

1. **Baca sinyal** — ESP32 membaca pin GPIO34 ribuan kali selama
   100 milidetik (5 siklus listrik 50 Hz).
2. **Hitung RMS** — dari semua sampel dihitung rata-rata (titik tengah
   sinyal AC), lalu akar rata-rata kuadrat simpangannya. Hasilnya
   adalah tegangan RMS di sisi ADC.
3. **Kalibrasi** — nilai RMS ADC dikali `FAKTOR_KALIBRASI` menjadi
   tegangan PLN dalam volt.
4. **Rata-rata tampil** — 5 pengukuran terakhir dirata-rata supaya
   angka di LCD stabil, lalu LCD + Serial diperbarui tiap 0,5 detik.
5. **Peringatan** — kalau tegangan di luar 198–231 volt, baris pertama
   LCD berubah menjadi "WASPADA TEGANGAN" dan Serial Monitor ikut
   memberi peringatan. Kalau banyak sampel ADC mentok di 0 atau 4095,
   Serial memberi tahu bahwa trimpot ZMPT101B perlu dikecilkan.

Tegangan PLN normal 220 volt; batas wajarnya 198–231 volt (SPLN:
+5% / −10%). Turun atau naik sedikit dari 220 volt masih wajar.

## Kalibrasi (wajib sekali di awal)

Angka faktor kalibrasi bawaan (`FAKTOR_KALIBRASI = 220.0`) adalah
perkiraan — tiap modul ZMPT101B berbeda karena posisi trimpotnya.

1. Ukur tegangan PLN sebenarnya dengan multimeter (mis. 221 volt).
2. Lihat angka di LCD (mis. tampil 205 volt).
3. Faktor baru = faktor lama × 221 / 205.
4. Ubah `FAKTOR_KALIBRASI` di sketch, upload ulang, cek lagi sampai
   angka LCD sama dengan multimeter (selisih di bawah 2 volt).

Kalau angka LCD 0 volt padahal PLN menyala, periksa kabel OUT ke
GPIO34 dan putar trimpot ZMPT101B searah jarum jam sedikit demi
sedikit sampai angka muncul.

## Konfigurasi di sketch

| Konstanta | Nilai bawaan | Arti |
|---|---|---|
| `PIN_ZMPT_OUT` | 34 | Output analog ZMPT101B (ADC1) |
| `PIN_LCD_SDA` | 21 | SDA bus I2C LCD |
| `PIN_LCD_SCL` | 22 | SCL bus I2C LCD |
| `FAKTOR_KALIBRASI` | 220.0 | Volt PLN per 1 volt RMS di ADC |
| `JENDELA_SAMPEL_MS` | 100 | Jendela baca (5 siklus 50 Hz) |
| `INTERVAL_TAMPIL_MS` | 500 | LCD + Serial diperbarui tiap 0,5 detik |
| `JUMLAH_RATA_RATA` | 5 | Pengukuran yang dirata-rata |
| `TEGANGAN_MIN_WAJAR_V` | 198.0 | Batas bawah wajar PLN |
| `TEGANGAN_MAKS_WAJAR_V` | 231.0 | Batas atas wajar PLN |
| `BAUD_SERIAL` | 115200 | Kecepatan Serial Monitor |

## Compile (terverifikasi)

- Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0, arduino-cli 1.6.0
- Sketch: 325.517 byte (24%) dari program storage; RAM 24.728 byte (7%)
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)

## Catatan

- ZMPT101B WAJIB dicatu 3V3 di rangkaian ini. Kalau dicatu 5V,
  keluarannya bisa melewati 3,3 volt dan merusak pin ADC ESP32.
- GPIO34 adalah pin input-only ADC1 — tidak bisa dipakai sebagai
  output, tapi memang hanya dipakai untuk membaca sensor.
- LCD I2C 16x2 umumnya beralamat 0x27; kalau LCD tidak menampilkan
  apa-apa, cek alamatnya dengan I2C scanner (ada yang 0x3F).
- Angka di LCD adalah tegangan RMS hasil hitung, bukan tegangan puncak
  — jadi langsung bisa dibandingkan dengan multimeter.
