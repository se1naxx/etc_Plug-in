/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
  ホタル（Hotaru）  Uno R3 側  0.4.0  -  MusashiIR プロジェクト
  ゲームボーイの赤外線で話すカートから、KISS MAIL の手紙を受け取り、パソコンの tool_hotaru.dll へ渡す。
  パソコンから預かった手紙を、KISS MAIL の「じゅしんする」で待っている実機へ送る（0.4.0 から）。

  つなぎ方（README の配線図と同じ）
    聞く : 5V - 10k を 2 本ならべる - D8 - 受光部品(短い足)、受光部品(長い足) - GND
    話す : D9 - 100 - 100 - 100 - 赤外線LED(長い足)、赤外線LED(短い足) - GND

  パソコンへは 115200 bps で、1 行ずつ「@種類,中身*確かめの数字」の形で送る。
    @H,HOTARU,MUSASHI-IR,0.4.0,1   名乗り。1 秒ごと(会話の間は除く)（最後の 1 は話し方の版）
    @M,25,24,47                    つながり具合: 25 回中、聞こえた回数、届いた回数、見えた光の長さ(us)
    @L                             光は見えたが、手紙ではない
    @G                             会話を始めた
    @D,30,<16進>                   手紙の中身（30 = 何文字目から、16進）。同じものを 2 回送る
    @R,0,3,0,153                   結果, 済んだ段, 計算で直した文字の数, 受け取った文字の数
  結果: 0 = 受け取れた / 2 あいさつ / 3 始まりの印 / 4 文字の読み落とし / 5 確かめ算 / 6 知らない命令 / 7 呼びかけ
    @V,SEND,1                      手紙を送れる版だと知らせる。名乗りのすぐ後
    @K,32                          預かった（何文字目からの分か）。始めるときは 200、やめたときは 201
    @E,0                           送った結果: 0 = 送れた / 1 = 相手が待っていない / 2 KISS MAIL ではない / 3 途中で切れた / 4 やめた。2 回送る
  パソコンから来る行（同じ形。どれも、使う人が「実機に送る」を押した時だけ）
    @T,32,<16進>                   手紙の中身を 16 文字ずつ預かる
    @S                             送り始める。@C  やめる
  送る間の @M は、呼びかけに答えた回数（聞こえた回数と届いた回数は同じ数になる）
*/
#include <Arduino.h>

static inline uint16_t now2()  { return TCNT1; }              // 0.5us ずつ進む時計
static inline bool light()     { return !(PINB & _BV(PB0)); } // D8 LOW = 光が来ている
static inline void led(bool on){ if (on) PORTB |= _BV(PB1); else PORTB &= ~_BV(PB1); }

//==CORE==
// ---- 待つ ----
void waitUs(uint16_t us) { uint16_t t = now2(); while ((uint16_t)(now2() - t) < us * 2) {} }
bool waitFor(bool want, uint16_t us) {
  uint16_t t = now2();
  while (light() != want) if ((uint16_t)(now2() - t) > us * 2) return false;
  return true;
}

// ---- 光の長さ (us) ----
// 数字のわけは README の「数字の根拠」にまとめてある。[決] = ゲームの決まりから決まる / [仮] = 試して選んだ余裕
// 出すとき。ゲームは「光 + 暗さ」を約 8.6us きざみで数え、15 以上を 1、26 以上を区切りと読む
const uint16_t ON_US = 50;                     // [仮] ゲームは 39us。39 だと見落とされることがあったので長め
const uint16_t ZERO_US = 58, ONE_US = 145;     // [決] 合計 108 と 195us。0 と 1 の範囲のまんなか寄り
const uint16_t END_US = 260;                   // [決] 合計 310us。区切りの範囲
// 読むとき。ゲームの間かく(光の終わりから終わりまで)は 0 = 110、1 = 171、区切り = 291us
const uint16_t MID_US = 140, SYNC_US = 230;    // [決] 110 と 171、171 と 291 の、ほぼまんなか
const uint16_t GAP_US = 205;                   // [決] 光を 1 つ落とすと 220us 以上になる。171 との間
// 待つ長さ
const uint16_t TURN_US = 150;                  // [仮] 相手が話し終えてから、聞く側に回るまでの間
const uint16_t TAIL_US = 200;                  // [仮] 自分の光の余韻が消えるまで
const uint16_t NOD_US = 220;                   // [仮] うなずく光の長さ。相手は約 21us ごとに見ている
const uint16_t READY_US = 250, NEXT_US = 400;  // [仮] 相手が読む用意をする間、次の文字までの間
const uint16_t REPLY_US = 2300;                // [決] ゲームが返事を待つ長さと同じ

void pulse(uint16_t darkUs) { led(true); waitUs(ON_US); led(false); waitUs(darkUs); }
void sendBits(uint8_t v) { for (uint8_t i = 0; i < 8; i++, v <<= 1) pulse((v & 0x80) ? ONE_US : ZERO_US); }

// ---- あいさつ用の 1 文字 (相手の合図を待たない形) ----
void sendHello(uint8_t v) { waitUs(TURN_US); sendBits(v); pulse(END_US); pulse(0); }
uint16_t lastL = 0;                            // 最後に見えた光の長さ
int readHello(uint16_t firstUs) {
  if (!waitFor(true, firstUs)) return -1;
  if (!waitFor(false, 400)) return -1;
  uint16_t e = now2(); uint8_t n = 0, v = 0;
  for (;;) {
    if (!waitFor(true, 400)) return -1;
    uint16_t b = now2();
    if (!waitFor(false, 200)) return -1;
    uint16_t t = now2(), p = (uint16_t)(t - e) / 2; e = t; lastL = (uint16_t)(t - b) / 2;
    if (p >= SYNC_US) return n >= 8 ? v : -1;  // 自分の光の余韻で 1 個多いことがある。最後の 8 個を使う
    if (++n > 9) return -1;
    v = (v << 1) | (p >= MID_US ? 1 : 0);
  }
}
bool helloAsReceiver() {                       // AA -> 55 , C3 -> 3C
  if (readHello(6000) != 0xAA) return false;
  sendHello(0x55);
  if (readHello(3000) != 0xC3) return false;
  sendHello(0x3C);
  waitUs(TAIL_US);                             // 自分の光の余韻を、相手の合図と読みちがえないように
  return true;
}
// つながり具合を測る。最後の 3C を返さないので、ロボポンは呼びかけを続けるだけ
const uint8_t ROUNDS = 25;                     // [仮] 1 回に測る数。約 0.2 秒ぶん
const uint8_t GOOD_ROUNDS = 2;                 // [仮] 全部通じた回が、これだけ続いたら始める
const uint8_t STEADY = 6;                      // [仮] 会話の途中で、続けて通じたらよしとする数
uint8_t heard, reached; uint16_t avgL;
void meter() {
  heard = reached = 0; uint32_t sum = 0;
  for (uint8_t i = 0; i < 6 && readHello(6000) != 0xAA; i++) {}
  for (uint8_t i = 0; i < ROUNDS; i++) {
    if (readHello(6000) != 0xAA) continue;
    heard++; sum += lastL;
    sendHello(0x55);
    if (readHello(3000) == 0xC3) reached++;
  }
  avgL = heard ? sum / heard : 0;
}
bool steady(uint8_t need) {                    // 会話の途中: 続けて need 回通じるまで待つ
  uint8_t ok = 0;
  for (uint16_t i = 0; i < 400; i++) {
    bool good = false;
    if (readHello(6000) == 0xAA) { sendHello(0x55); good = readHello(3000) == 0xC3; }
    ok = good ? ok + 1 : 0;
    if (ok >= need) return true;
  }
  return false;
}
bool helloAsSender() {                         // こちらから呼びかける
  uint8_t ok = 0;
  for (uint16_t i = 0; i < 600; i++) {
    sendHello(0xAA);
    if (readHello(REPLY_US) != 0x55) continue;     // ロボポンは 1 回おきに答える
    if (++ok < STEADY) { waitUs(2600); continue; }  // 何回か通じてから先へ進む
    sendHello(0xC3);
    if (readHello(REPLY_US) == 0x3C) return true;
  }
  return false;
}

// ---- 中身の 1 文字 (1 文字ごとに、光でうなずき合う形) ----
// 戻り値: 0〜255 = 読めた、-1 = 相手の光が来ない、-2 = 1 文字ぶん来たが読めなかった(次の文字へは進める)
int readByte() {
  if (!waitFor(true, 6000)) return -1;
  led(true); waitUs(NOD_US); led(false);       // うなずく
  if (!waitFor(false, 1000)) return -1;
  uint16_t e = now2(); uint8_t n = 0, v = 0; bool bad = false;
  for (;;) {                                   // 長い光か、静けさが来るまで読み、最後の 8 個を使う
    if (!waitFor(true, n ? 260 : 1500)) break;
    if (!waitFor(false, 110)) break;           // 長い光 = 次の文字の合図
    uint16_t t = now2(), p = (uint16_t)(t - e) / 2; e = t;
    if (n && p >= GAP_US) bad = true;             // 間があきすぎ = 光を 1 つ見のがした
    if (n < 20) n++;
    v = (v << 1) | (p >= MID_US ? 1 : 0);
  }
  return (n >= 8 && n <= 9 && !bad) ? v : -2;
}
void sendByte(uint8_t v) {
  led(true); waitUs(NOD_US); led(false); waitUs(READY_US);
  sendBits(v); pulse(0); waitUs(NEXT_US);
}

// ---- 会話 ----
uint8_t pk[8];                                 // F A L H E D C B
uint8_t sign[10], mail[153]; uint8_t mailN = 0; bool gotMail = false, isMail = false;
enum { OK_CLOSE, OK_NEXT, NG_HELLO, NG_HEAD, NG_BYTE, NG_SUM, NG_CMD, NG_CALL };

uint8_t fixedN = 0;                            // 計算で直した文字の数

// cnt 文字と確かめ算を読む。読めなかった文字が 1 つだけなら、確かめ算から逆に求める
// (全部の文字 + 確かめ算 = 0 になる決まりなので、残りの 1 つは計算で決まる)
int readBlock(uint8_t *to, uint16_t cnt) {
  uint8_t sum = 0; int hole = -1, c;
  for (uint16_t i = 0; i < cnt; i++) {
    c = readByte();
    if (c == -1) return NG_BYTE;
    if (c == -2) { if (hole >= 0) return NG_BYTE; hole = i; c = 0; }
    to[i] = c; sum += c;
    if (to == mail) mailN = i + 1;
  }
  c = readByte();
  if (c == -1) return NG_BYTE;
  if (c == -2) return hole >= 0 ? NG_BYTE : OK_NEXT;   // 確かめ算だけ読めない: 正しいかはロボポンが確かめる
  if (hole >= 0) { to[hole] = (uint8_t)-(sum + c); fixedN++; return OK_NEXT; }
  return (uint8_t)(sum + c) ? NG_SUM : OK_NEXT;
}

int talkOnce() {
  if (!helloAsReceiver()) return NG_HELLO;
  int h = readByte(), u = readByte();
  if (h == -1 || u == -1 || (h >= 0 && h != 'H') || (u >= 0 && u != 'u')) return NG_HEAD;
  int r = readBlock(pk, 8);
  if (r != OK_NEXT) return r;
  uint8_t cnt = pk[6], sum = 0;
  switch (pk[1]) {
    case 0x00: return OK_CLOSE;                // おわり
    case 0x08: {                               // 「そちらは何のソフト？」
      if (cnt != sizeof sign) return NG_CMD;   // 10 文字 = 名前を聞く。本当に KISS MAIL かは、次の命令で確かめる
      static const uint8_t me[sizeof sign] = { 0, 'K','I','S','S','-','M','A','I','L' };
      if (!helloAsSender()) return NG_CALL;
      for (uint8_t i = 0; i < sizeof sign; i++) { sendByte(me[i]); sum += me[i]; }
      sendByte((uint8_t)-sum);
      return OK_NEXT;
    }
    case 0x0B: {                               // 「これを受け取って」
      if (cnt != sizeof sign && cnt != sizeof mail) return NG_CMD;
      uint8_t *to = cnt == sizeof sign ? sign : mail;
      r = readBlock(to, cnt);
      for (uint8_t i = 0; i < cnt; i++) sum += to[i];
      if (r != OK_NEXT) return r;
      // 最初の 10 文字には「KISS-MAIL」が書いてあるはず。ちがう相手なら、ここでやめる
      if (to == sign) { if (memcmp(sign + 1, "KISS-MAIL", 9)) return NG_CMD; isMail = true; }
      else if (!isMail) return NG_CMD;
      sendByte((uint8_t)-sum);                 // 「合っていたよ」
      if (to == mail) gotMail = true;
      return OK_NEXT;
    }
  }
  return NG_CMD;                               // 知らない命令には答えない
}

// ---- 送る側（パソコンから預かった手紙を、待っている実機へ） ----
uint8_t post[153]; uint16_t postHave = 0;       // 16 文字ずつ、10 個そろったら送れる
bool sending = false;
enum { SENT, S_NOBODY, S_NOTMAIL, S_BROKEN, S_STOPPED };

void probe() {                                 // つながり具合: 25 回呼んで、答えた数
  heard = 0; uint32_t sum = 0;
  for (uint8_t i = 0; i < ROUNDS; i++)
    for (uint8_t twice = 0; twice < 2; twice++) {     // ゲームは 1 回おきに答える
      sendHello(0xAA);
      if (readHello(REPLY_US) == 0x55) { heard++; sum += lastL; waitUs(2600); break; }
    }
  reached = heard; avgL = heard ? sum / heard : 0;
}
void order(uint8_t cmd, uint8_t f, uint8_t l, uint8_t h, uint8_t e, uint8_t d, uint8_t c, uint8_t b) {
  const uint8_t o[8] = { f, cmd, l, h, e, d, c, b };
  uint8_t sum = 0;
  sendByte('H'); sendByte('u');
  for (uint8_t i = 0; i < 8; i++) { sendByte(o[i]); sum += o[i]; }
  sendByte((uint8_t)-sum);
}
bool giveBlock(const uint8_t *from, uint8_t cnt) {      // 相手の返事が、確かめ算と同じなら届いている
  uint8_t sum = 0;
  for (uint8_t i = 0; i < cnt; i++) { sendByte(from[i]); sum += from[i]; }
  sendByte((uint8_t)-sum);
  return readByte() == (uint8_t)-sum;
}
// 命令の並びと場所は、ゲーム（KISS MAIL）が送る時と同じ。最初に名前を読む場所は、次に書く場所と同じなので、
// 「KISS-MAIL」と読めれば、相手の中の並びも同じだと分かる
uint8_t sendMail() {
  static const uint8_t me[sizeof sign] = { 1, 'K','I','S','S','-','M','A','I','L' };
  if (!helloAsSender()) return S_NOBODY;
  order(0x08, 0x30, 0xD5, 0xC6, 0x00, 0xC4, sizeof sign, 0);
  bool ok = false;
  for (uint8_t i = 0; i < 200 && !ok; i++) ok = helloAsReceiver();
  if (!ok) return S_BROKEN;
  if (readBlock(sign, sizeof sign) != OK_NEXT) return S_BROKEN;
  if (memcmp(sign + 1, me + 1, sizeof sign - 1)) return S_NOTMAIL;
  if (!helloAsSender()) return S_BROKEN;
  order(0x0B, 0x30, 0x00, 0xC4, 0xD5, 0xC6, sizeof sign, 0);
  if (!giveBlock(me, sizeof me)) return S_BROKEN;
  if (!helloAsSender()) return S_BROKEN;
  order(0x0B, 0x30, 0x00, 0xC6, 0x00, 0xC6, sizeof post, 0x8B);
  if (!giveBlock(post, sizeof post)) return S_BROKEN;   // ここを過ぎれば、手紙はまちがいなく届いている
  if (!helloAsSender()) return S_BROKEN;
  order(0x00, 0x30, 0x00, 0xC6, 0x00, 0xC6, sizeof post, 0x8B);
  waitUs(2600);
  for (uint8_t i = 0; i < 8; i++) {                     // まだ答えるなら、「おわり」が届いていない
    sendHello(0xAA);
    if (readHello(REPLY_US) == 0x55) return S_BROKEN;
  }
  return SENT;
}
//==END==

// ---- パソコンへ送る（CRC-8、多項式 0x07、@ と * の間） ----
uint8_t crc;
void putCh(char c) {
  Serial.write(c);
  crc ^= (uint8_t)c;
  for (uint8_t i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)(crc << 1) ^ 0x07 : (uint8_t)(crc << 1);
}
void putHex(uint8_t v) { const char *h = "0123456789ABCDEF"; putCh(h[v >> 4]); putCh(h[v & 15]); }
void putNum(uint16_t v) { char b[6]; utoa(v, b, 10); putCh(','); for (char *p = b; *p; p++) putCh(*p); }
void begin(char kind) { Serial.write('@'); crc = 0; putCh(kind); }
void end() { uint8_t c = crc; Serial.write('*'); putHex(c); Serial.write('\r'); Serial.write('\n'); }

// ---- パソコンから来る行 ----
char inLine[56]; uint8_t inN = 0;
int8_t hexOf(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
void sayAck(uint8_t v) { begin('K'); putNum(v); end(); }
void sayEnd(uint8_t v) { for (uint8_t twice = 0; twice < 2; twice++) { begin('E'); putNum(v); end(); } }
void onLine() {
  if (inN < 5 || inLine[0] != '@' || inLine[inN - 3] != '*') return;
  uint8_t c = 0;
  for (uint8_t i = 1; i < inN - 3; i++) {
    c ^= (uint8_t)inLine[i];
    for (uint8_t k = 0; k < 8; k++) c = (c & 0x80) ? (uint8_t)(c << 1) ^ 0x07 : (uint8_t)(c << 1);
  }
  int8_t a = hexOf(inLine[inN - 2]), b = hexOf(inLine[inN - 1]);
  if (a < 0 || b < 0 || c != (uint8_t)(a << 4 | b)) return;      // 壊れた行は捨てる。返事がないので、パソコンが送りなおす
  uint8_t len = inN - 3;
  if (inLine[1] == 'C' && len == 2) { if (sending) { sending = false; sayEnd(S_STOPPED); } sayAck(201); return; }
  if (sending) { if (inLine[1] == 'S' && len == 2) sayAck(200); return; }
  if (inLine[1] == 'S' && len == 2) { if (postHave == 0x3FF) { sending = true; sayAck(200); } return; }
  if (inLine[1] != 'T' || inLine[2] != ',') return;
  uint16_t at = 0; uint8_t i = 3;
  for (; i < len && inLine[i] >= '0' && inLine[i] <= '9' && i < 6; i++) at = at * 10 + (inLine[i] - '0');
  if (i == 3 || i >= len || inLine[i++] != ',' || at >= sizeof post || at % 16) return;
  uint8_t want = sizeof post - at < 16 ? sizeof post - at : 16;
  if (len - i != want * 2) return;
  uint8_t part[16];
  for (uint8_t k = 0; k < want; k++) {
    int8_t h = hexOf(inLine[i + 2 * k]), l = hexOf(inLine[i + 2 * k + 1]);
    if (h < 0 || l < 0) return;
    part[k] = h << 4 | l;
  }
  if (at == 0) postHave = 0;                    // 新しい手紙。前の手紙とまざらないように
  memcpy(post + at, part, want); postHave |= 1u << (at / 16);
  sayAck(at);
}
void hearPC() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '@') inN = 0;
    if (ch == '\n') { onLine(); inN = 0; }
    else if (ch != '\r') { if (inN < sizeof inLine) inLine[inN++] = ch; else inN = 0; }
  }
}

unsigned long saidAt = 0;                      // 最後に名乗った時刻
void sayHello() {
  begin('H'); for (const char *p = ",HOTARU,MUSASHI-IR,0.4.0,1"; *p; p++) putCh(*p); end();
  begin('V'); for (const char *p = ",SEND,1"; *p; p++) putCh(*p); end();
  saidAt = millis();
}
void sayMail() {
  for (uint8_t twice = 0; twice < 2; twice++)
    for (uint8_t at = 0; at < mailN; at += 16) {
      begin('D'); putNum(at); putCh(',');
      for (uint8_t i = at; i < mailN && i < at + 16; i++) putHex(mail[i]);
      end();
    }
}

void setup() {
  pinMode(8, INPUT); digitalWrite(9, LOW); pinMode(9, OUTPUT); pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  TCCR1A = 0; TCCR1B = _BV(CS11);              // 16MHz / 8 = 0.5us
  sayHello();
}

const uint8_t LISTEN_MS = 60;                  // [仮] ホタルの窓は 30ms ごとに読むので、その 2 回ぶん
const uint8_t TRIES = 150;                     // [仮] 相手が見つからない時に、あきらめるまでの回数（約 40 秒）
void sendLoop() {
  uint8_t good = 0;
  for (uint8_t i = 0; i < TRIES; i++) {
    hearPC();
    if (!sending) return;                      // 使う人がやめた
    if (millis() - saidAt >= 1000) sayHello();
    Serial.flush();
    digitalWrite(LED_BUILTIN, HIGH);
    noInterrupts(); probe(); interrupts();
    digitalWrite(LED_BUILTIN, LOW);
    begin('M'); putNum(heard); putNum(reached); putNum(avgL); end();
    // 測っている間は、パソコンの行を聞けない。「やめる」が届くように、ここで少し聞く
    for (unsigned long t = millis(); millis() - t < LISTEN_MS;) hearPC();
    if (!sending) return;
    good = heard == ROUNDS ? good + 1 : 0;
    if (good < GOOD_ROUNDS) continue;
    begin('G'); end(); Serial.flush();
    noInterrupts(); uint8_t r = sendMail(); led(false); interrupts();
    sending = false; sayEnd(r);
    return;
  }
  sending = false; sayEnd(S_NOBODY);
}

void loop() {
  static uint8_t good = 0;
  hearPC();
  if (sending) { good = 0; sendLoop(); return; }
  if (!waitFor(true, 20000)) {                 // 光が来るまで待つ
    good = 0;
    if (millis() - saidAt >= 1000) sayHello();
    return;
  }
  if (millis() - saidAt >= 1000) sayHello();
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.flush();
  noInterrupts(); meter(); interrupts();
  digitalWrite(LED_BUILTIN, LOW);
  if (!heard) { good = 0; begin('L'); end(); return; }
  begin('M'); putNum(heard); putNum(reached); putNum(avgL); end();
  good = (heard == ROUNDS && reached == ROUNDS) ? good + 1 : 0;
  if (good < GOOD_ROUNDS) return;
  good = 0;
  begin('G'); end(); Serial.flush();

  noInterrupts();
  gotMail = isMail = false; mailN = 0; fixedN = 0;
  int r = NG_HELLO; uint8_t steps = 0;
  for (uint8_t miss = 0; miss < 20;) {
    if (!steady(STEADY)) { r = NG_HELLO; break; }
    r = talkOnce();
    if (r == OK_NEXT) { steps++; continue; }
    if (r == NG_HELLO) { miss++; continue; }
    break;
  }
  led(false);
  interrupts();
  if (r == OK_CLOSE && !gotMail) r = NG_CMD;   // 手紙なしで「おわり」が来た
  sayMail();
  begin('R'); putNum(r); putNum(steps); putNum(fixedN); putNum(mailN); end();
}
