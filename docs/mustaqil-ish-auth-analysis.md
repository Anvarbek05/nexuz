# Nexuz — mustaqil ish: 10 qadam va autentifikatsiya tahlili

**Fan:** Dasturiy injiniringga kirish  
**Loyiha:** Nexuz v0.9.0 (FastAPI, JS, SQLite/PostgreSQL)  
**Tahlil:** 2026-12-01  
**Tegishli manba:** `app/routers/auth.py`, `app/services/accounts.py`, `app/web.py`, `app/db.py`, `app/security.py`, `tests/`

> Ushbu hujjat kod va loyihaning tavsifiga asoslangan. Haqiqiy foydalanuvchi suhbatlari, ish vaqti jurnali, CI skrinshotlari va ishlab turgan deployment holati tekshirilmagan; ularni bo‘lib o‘tgan deb taqdim etmaslik kerak.

## 1. Muammo
PDF vositalaridan foydalanuvchilar o‘z hisobiga, foydalanish limitlariga va xavfsiz login/logout imkoniyatiga muhtoj. Aktyorlar: mehmon, ro‘yxatdan o‘tgan foydalanuvchi, Premium mijoz va administrator. Asosiy muammo — PDF xizmatlarini foydalanuvchiga bog‘langan, nazorat qilinadigan va xavfsiz ko‘rinishda taqdim etish.

## 2. Jarayon modeli
Waterfall — chiziqli bosqichlar; V-model — har bosqichga mos test; Agile/iterativ — kichik foydali iteratsiyalar; Spiral — risk asosidagi bosqichlar. **Tanlov: Agile**: modullarni ajratib yetkazish, foydalanuvchi fikriga moslashish, testlarni har bosqichda bajarish.

User story'lar (kamida 10 ta): 1) mehmon sifatida PDF vositasini sinash, 2) email bilan registratsiya, 3) parol bilan login, 4) logout, 5) /api/me orqali limitni ko‘rish, 6) emailni tasdiqlash, 7) parol tiklash, 8) barcha eski sessiyalarni bekor qilish, 9) hisobni o‘chirish, 10) Premium rejaga o‘tish, 11) administrator orqali Premium boshqarish, 12) uch tilda ishlash.

**Taklif qilingan 1-sprint:** register/login → session cookie → /api/me → pytest → kod ko‘rigi.

## 3. Reja
Rollar: mahsulot egasi, dasturchi, testchi. Rejalashtirish: talablar 4 s; UML 6 s; UX 5 s; API/DB 12 s; xavfsizlik/email 10 s; test 8 s; hujjat 6 s. **Jami 51 soat** — taxmin. Haqiqiy vaqt jadvalini ish jarayonida to‘ldirish zarur.

## 4. Talablar
**Funksional (12):** registratsiya; email normalizatsiyasi; parol validatsiyasi; login; logout; /api/me; emailni tasdiqlash; tiklash; eski sessiyalarni bekor qilish; hisobni o‘chirish; rate-limit; admin Premium.

**Nofunksional (8):** scrypt parol xeshi; HttpOnly cookie; HTTPS'da Secure va HSTS; Origin nazorati; uch tilli xabar; SQLite/PostgreSQL; yaroqsiz login uchun umumiy javob; kriptografik tasodifiy tokenlar.

## 5. Arxitektura
```mermaid
flowchart LR
  Browser[Browser HTML/JS] --> Router[FastAPI auth router]
  Router --> Service[Account service]
  Service --> DB[(Users, Sessions, Email tokens)]
  Router --> Cookie[HttpOnly session cookie]
```

```mermaid
sequenceDiagram
  participant B as Browser
  participant A as Auth API
  participant S as Accounts Service
  participant D as Database
  B->>A: POST /api/auth/login (email, password)
  A->>S: authenticate()
  S->>D: SELECT user
  S-->>A: Password verified using scrypt
  A->>S: create_session()
  S->>D: INSERT SHA-256(token)
  A-->>B: Set-Cookie: nexuz_session
  B->>A: GET /api/me with cookie
  A->>S: user_for_token()
  S->>D: SELECT matching token hash
  A-->>B: user and quota
```

Pattern: **Service Layer / layered architecture**, chunki HTTP, biznes qoidalar va DB alohida modullarda.

## 6. UX
To‘rt asosiy ekran: login, register, account, forgot/reset. Muhim xatolar: noto‘g‘ri email, qisqa parol, eskirgan token, sessiya tugashi. Foydalanuvchi sinovining real dalillarini keyin kiritish kerak.

## 7. Kodlash
Server: Python FastAPI/Pydantic; HTML Jinja2; JS; SQL. Kodlash qoidalari: `snake_case`, HTTP/biznes mantiqni ajratish, parametrli SQL, secret'ni log qilmaslik, xavfsiz xatolar, o‘zgarishlarga test.

## 8. Sifat va xavfsizlik
`accounts.py`: scrypt + salt, `hmac.compare_digest`, sessiya/email token uchun SHA-256 xesh. `web.py`: `HttpOnly`, `SameSite=Lax`, HTTPS bo‘lsa `Secure`. `main.py`: begona `Origin` bo‘yicha 403. `security.py`: nonce asosidagi CSP, HSTS, X-Frame-Options. `routers/admin.py`: `X-Admin-Token` tekshiruvi. Qoldiq risklar: in-memory rate limit ko‘p instansda birlashtirilmagan; xavfsizlik konfiguratsiyasini production audit qilish kerak.

## 9. Test va metrikalar
Mavjud pytest namunalari: `test_register_signs_you_in`, `test_me_without_signing_in`, `test_login_logout`, `test_too_many_wrong_passwords_are_stopped`, `test_other_websites_cannot_act_for_you`, `test_register_sends_a_link_and_the_link_confirms`, `test_reset_password_full_flow`, `test_expired_token_is_refused`. Test fayllari mavjudligi tasdiqlandi; ushbu tahlilda test suite bajarilmadi.

Halstead **o‘quv misoli** (repo funksiyasining aynan nusxasi emas):
```python
def active(x):
    if not x:
        return False
    return x == True
```
Belgilangan tokenlash bo‘yicha operatorlar N1=5, n1=4, operandlar N2=4, n2=3; n=7, N=9; volume V≈25.27; difficulty≈2.67; effort≈67.39. Bir dona `if` uchun V(G)=2.

## 10. Risk va qo‘llab-quvvatlash
| Risk | Ehtimol | Chora |
|---|---|---|
| Render’da SQLite ma’lumoti yo‘qolishi | yuqori | PostgreSQL DATABASE_URL |
| Email xizmati ishlamasligi | o‘rta | monitoring, foydalanuvchi xabari |
| Distributed rate limiting zaifligi | o‘rta | Redis/DB-based limiter |
| PDF xotirani to‘ldirishi | o‘rta | MAX_BUSY, hajm cheklovi |
| Payment/provider kalitlari noto‘g‘ri | o‘rta | sandbox, secret rotation |

Himoya uchun qo‘shimcha dalillar: haqiqiy ish vaqti jurnali, 3 ta foydalanuvchi fikri, real ekran screenshotlari, `pytest` natijasi screenshotlari.

## Autentifikatsiya: credential va tokenlar
- `POST /api/auth/register` emailni normallashtiradi, parolni scrypt bilan xeshlaydi, yangi sessiya ochadi.
- `POST /api/auth/login` IP/email urinishlarini cheklaydi va scrypt hash bilan autentifikatsiya qiladi.
- `secrets.token_urlsafe(32)` sessiya tokenini yaratadi. Brauzer cookie'da tokenni, DB `sessions.token_hash` da SHA-256 xeshini saqlaydi. `SESSION_DAYS=30`.
- `POST /api/auth/logout` bazadagi sessiyani o‘chiradi va cookie'ni tozalaydi.
- `POST /api/auth/forgot`, `/reset`, `/verify`: muddati cheklangan, bir martalik token; emailda havola yuborish `RESEND_API_KEY` sozlanganda yoqiladi. Verify 48 soat, reset 60 minut.
- Reset eski sessiyalarni bekor qiladi. `ADMIN_TOKEN` va payment kalitlari environment'dan olinadi.

**Manbalar:** [Nexuz README](../README.md), [Auth API](../app/routers/auth.py), [Account service](../app/services/accounts.py), [Database](../app/db.py), [Cookie utilities](../app/web.py), [Security middleware](../app/security.py), [pytest](../tests/).
