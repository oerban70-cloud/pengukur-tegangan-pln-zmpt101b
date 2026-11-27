/*
  Pengukur Tegangan PLN dengan ZMPT101B + LCD I2C
  =================================================
  Alat ini mengukur tegangan listrik PLN (220 volt AC) di rumah dan
  menampilkannya di LCD 16x2, lengkap dengan peringatan kalau tegangan
  di luar batas wajar (198-231 volt). Hasilnya juga tampil di Serial
  Monitor (115200 baud).

  Cara kerja:
  1. Sensor ZMPT101B mengubah tegangan PLN 220 volt AC menjadi sinyal
     AC kecil (0-3,3 volt) yang aman dibaca ADC ESP32.
  2. ESP32 membaca pin analog ribuan kali selama 100 milidetik
     (5 siklus listrik 50 Hz), lalu menghitung nilai RMS-nya.
  3. Nilai RMS dikali faktor kalibrasi menjadi tegangan PLN dalam volt.
  4. Tegangan tampil di LCD tiap 0,5 detik, dirata-rata dari 5
     pengukuran terakhir supaya angkanya stabil.

  !!! PERINGATAN KESELAMATAN — BACA SEBELUM MERANGKAI !!!
  - Tegangan PLN 220 volt AC BERBAHAYA dan bisa membunuh. Proyek ini
    HANYA untuk yang sudah paham listrik AC.
  - MATIKAN listrik PLN (cabut steker / turunkan MCB) saat merangkai
    kabel ke terminal L dan N sensor ZMPT101B.
  - JANGAN PERNAH menyentuh terminal L/N, kabel PLN, atau bagian
    logam apa pun di sisi PLN saat listrik menyala.
  - Setelah selesai, tutup semua bagian bertegangan dengan isolasi /
    kotak penutup sebelum alat dinyalakan.
  - Sensor ZMPT101B punya trimpot kalibrasi — putar pelan-pelan
    memakai obeng berisolasi, jangan sentuh PCB saat listrik menyala.

  Kalibrasi (WAJIB sekali di awal):
  1. Ukur tegangan PLN sebenarnya dengan multimeter (mis. 221 volt).
  2. Lihat angka di LCD (mis. tampil 205 volt).
  3. FAKTOR_KALIBRASI baru = FAKTOR_KALIBRASI lama x 221 / 205.
  4. Ubah FAKTOR_KALIBRASI di bawah, upload ulang, cek lagi sampai
     angka LCD sama dengan multimeter (selisih di bawah 2 volt).

  Video penjelasan (60 detik): https://youtube.com/shorts/GoKdqrEmz7E
  Repo: https://github.com/oerban70-cloud/pengukur-tegangan-pln-zmpt101b
*/

// ---------- Konfigurasi pin ----------
const uint8_t PIN_ZMPT_OUT = 34;  // output analog ZMPT101B (ADC1, input-only)
const uint8_t PIN_LCD_SDA  = 21;  // SDA bus I2C LCD (default ESP32)
const uint8_t PIN_LCD_SCL  = 22;  // SCL bus I2C LCD (default ESP32)

// ---------- Konfigurasi sensor ----------
const float   FAKTOR_KALIBRASI    = 220.0;  // volt PLN per 1 volt RMS di ADC (kalibrasi, lihat atas)
const uint8_t RESOLUSI_ADC_BIT    = 12;     // ADC ESP32 12 bit (0-4095)
const float   TEGANGAN_ADC_MAKS_V = 3.3;    // ADC 11 dB: rentang 0-3,3 volt
const unsigned long JENDELA_SAMPEL_MS = 100;  // 100 ms = 5 siklus listrik 50 Hz

// ---------- Konfigurasi tampilan ----------
const unsigned long INTERVAL_TAMPIL_MS = 500;  // LCD + Serial diperbarui tiap 0,5 detik
const uint8_t JUMLAH_RATA_RATA = 5;      // rata-rata 5 pengukuran terakhir (angka stabil)
const float   TEGANGAN_MIN_WAJAR_V = 198.0;  // batas bawah wajar PLN (SPLN -10%)
const float   TEGANGAN_MAKS_WAJAR_V = 231.0;  // batas atas wajar PLN (SPLN +5%)
const unsigned long BAUD_SERIAL = 115200;

// ---------- Library ----------
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);  // LCD 16x2, alamat I2C 0x27

// ---------- Buffer rata-rata ----------
float riwayatTeganganV[JUMLAH_RATA_RATA] = {0, 0, 0, 0, 0};
uint8_t indeksRiwayat = 0;
uint8_t jumlahRiwayat = 0;
unsigned long waktuTampilTerakhirMs = 0;

// ---------- Baca tegangan RMS dari ZMPT101B ----------
// Membaca pin analog selama JENDELA_SAMPEL_MS, menghitung rata-rata
// (titik tengah sinyal AC) lalu simpangan RMS terhadap rata-rata itu.
// Mengembalikan tegangan PLN dalam volt (sudah dikali FAKTOR_KALIBRASI).
// Mengisi jumlahSampelJenuh dengan banyaknya sampel yang mentok di 0
// atau 4095 (tanda trimpot ZMPT101B perlu dikecilkan).
float bacaTeganganRmsV(unsigned long &jumlahSampelJenuh) {
  const uint16_t adcMaksimum = (1 << RESOLUSI_ADC_BIT) - 1;  // 4095
  unsigned long jumlahSampel = 0;
  unsigned long jumlahNilaiAdc = 0;
  jumlahSampelJenuh = 0;

  // Tahap 1: kumpulkan sampel selama satu jendela (100 ms).
  // Simpan jumlah kuadratnya nanti di tahap 2 — karena rata-rata
  // (offset DC) baru diketahui setelah semua sampel terkumpul, kita
  // simpan dulu sampel mentahnya di buffer kecil.
  const uint16_t KAPASITAS_BUFFER = 600;  // 100 ms / ~0,16 ms per sampel
  uint16_t bufferSampel[KAPASITAS_BUFFER];
  unsigned long waktuMulaiMs = millis();
  while (millis() - waktuMulaiMs < JENDELA_SAMPEL_MS) {
    if (jumlahSampel >= KAPASITAS_BUFFER) {
      break;
    }
    uint16_t nilaiAdc = analogRead(PIN_ZMPT_OUT);
    bufferSampel[jumlahSampel] = nilaiAdc;
    jumlahNilaiAdc += nilaiAdc;
    if (nilaiAdc == 0 || nilaiAdc == adcMaksimum) {
      jumlahSampelJenuh++;
    }
    jumlahSampel++;
  }

  // Tahap 2: rata-rata = titik tengah sinyal AC (sekitar 1,65 volt).
  float rataRataAdc = (float)jumlahNilaiAdc / (float)jumlahSampel;

  // Tahap 3: RMS = akar rata-rata kuadrat simpangan dari titik tengah.
  double jumlahKuadrat = 0.0;
  for (unsigned long i = 0; i < jumlahSampel; i++) {
    float simpangan = (float)bufferSampel[i] - rataRataAdc;
    jumlahKuadrat += (double)(simpangan * simpangan);
  }
  float rmsAdc = sqrt(jumlahKuadrat / (double)jumlahSampel);

  // Tahap 4: ubah hitungan ADC menjadi volt, lalu kali faktor kalibrasi.
  float rmsVoltAdc = rmsAdc * TEGANGAN_ADC_MAKS_V / (float)adcMaksimum;
  return rmsVoltAdc * FAKTOR_KALIBRASI;
}

// ---------- Tampilkan tegangan di LCD ----------
// Baris 1: "Tegangan PLN" (normal) atau "WASPADA TEGANGAN" (di luar
// batas wajar). Baris 2: angka + "V AC", mis. "220.4 V AC".
void tampilkanLcd(float teganganV) {
  bool diLuarBatas = (teganganV < TEGANGAN_MIN_WAJAR_V) ||
                     (teganganV > TEGANGAN_MAKS_WAJAR_V);
  lcd.setCursor(0, 0);
  if (diLuarBatas) {
    lcd.print("WASPADA TEGANGAN");
  } else {
    lcd.print("Tegangan PLN    ");
  }
  lcd.setCursor(0, 1);
  lcd.print(teganganV, 1);
  lcd.print(" V AC      ");
}

// ---------- Tampilkan tegangan di Serial Monitor ----------
void tampilkanSerial(float teganganV, unsigned long jumlahSampelJenuh) {
  Serial.print("Tegangan PLN: ");
  Serial.print(teganganV, 1);
  Serial.print(" V AC");
  if (teganganV < TEGANGAN_MIN_WAJAR_V || teganganV > TEGANGAN_MAKS_WAJAR_V) {
    Serial.print("  <-- DI LUAR BATAS WAJAR (198-231 V)");
  }
  if (jumlahSampelJenuh > 0) {
    Serial.print("  [ADC jenuh: ");
    Serial.print(jumlahSampelJenuh);
    Serial.print(" sampel — kecilkan trimpot ZMPT101B]");
  }
  Serial.println();
}

void setup() {
  Serial.begin(BAUD_SERIAL);

  // ADC: rentang penuh 0-3,3 volt di pin ZMPT101B.
  analogSetPinAttenuation(PIN_ZMPT_OUT, ADC_11db);
  analogReadResolution(RESOLUSI_ADC_BIT);

  // LCD I2C di pin SDA/SCL standar ESP32.
  Wire.begin(PIN_LCD_SDA, PIN_LCD_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Tegangan PLN");
  lcd.setCursor(0, 1);
  lcd.print("mengukur...");

  Serial.println("=== PENGUKUR TEGANGAN PLN ===");
  Serial.println("Sensor ZMPT101B -> GPIO34, LCD I2C 0x27");
  Serial.println("AWAS: 220V AC berbahaya — jangan sentuh terminal L/N!");
}

void loop() {
  unsigned long sekarangMs = millis();
  if (sekarangMs - waktuTampilTerakhirMs < INTERVAL_TAMPIL_MS) {
    return;
  }
  waktuTampilTerakhirMs = sekarangMs;

  // Ukur tegangan RMS sekali (100 ms), lalu masukkan ke rata-rata.
  unsigned long jumlahSampelJenuh = 0;
  float teganganBaruV = bacaTeganganRmsV(jumlahSampelJenuh);
  riwayatTeganganV[indeksRiwayat] = teganganBaruV;
  indeksRiwayat = (indeksRiwayat + 1) % JUMLAH_RATA_RATA;
  if (jumlahRiwayat < JUMLAH_RATA_RATA) {
    jumlahRiwayat++;
  }

  float jumlahTeganganV = 0.0;
  for (uint8_t i = 0; i < jumlahRiwayat; i++) {
    jumlahTeganganV += riwayatTeganganV[i];
  }
  float teganganRataV = jumlahTeganganV / (float)jumlahRiwayat;

  tampilkanLcd(teganganRataV);
  tampilkanSerial(teganganRataV, jumlahSampelJenuh);
}
