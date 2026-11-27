# Step 6: how to put this version into your project (Windows)

Do part 1 first. Parts 2 to 6 are for the live website on Render. Do them in this order.

## Part 1. Update your computer and test it

1. Close `uvicorn` in the VS Code terminal (press Ctrl+C).
2. Extract the zip. You get a folder named `nexuz-pro`. Open it: you must see `app`, `static`, `tests`,
   `requirements.txt` directly inside.
3. Open your project folder (`D:\nexuz-pro`) in File Explorer.
4. DELETE these three folders from your project: `app`, `static`, `tests`.
   (Do NOT delete `venv`, `.git` or `data`.)
5. COPY into your project, from the extracted folder: `app`, `static`, `tests`, and the files
   `requirements.txt`, `requirements-dev.txt`, `render.yaml`, `README.md`, `HANDOFF.md`, `HOW_TO_UPDATE.md`, `.gitignore`.
6. Check: `D:\nexuz-pro\app\services\payments.py` exists, and there is NO `tests\tests` folder.
7. In the VS Code terminal:
   ```
   venv\Scripts\activate
   pip install -r requirements-dev.txt
   pytest
   ```
   Expect: everything green, `0 failed`. The number is bigger than 75 now (new tests for accounts, limits, payments).
   If something is red, copy the red text and send it to me.
8. Start the site and try it:
   ```
   uvicorn app.main:app --reload
   ```
   Open http://127.0.0.1:8000. Click "Sign in", create an account, use a tool, open "Pricing", "Privacy", "Terms".
   Your accounts on your own computer are in the file `D:\nexuz-pro\data\nexuz.db` (git ignores it).
9. Try the limits: use any tool 5 times without signing in. The 6th time you must see a message that the free
   uses for today are finished. After you sign in you get 25 uses a day.
10. Save to GitHub (Render redeploys by itself):
    ```
    git add .
    git commit -m "Step 6: accounts, limits, legal pages, payments (off)"
    git push
    ```

IMPORTANT: until you finish part 2, the live site REFUSES new accounts (it shows "Creating accounts is not
available yet"). This is on purpose. Render's free disk is erased every time the site sleeps or redeploys, so
accounts saved there would disappear.

## Part 2. A database for the live site (needed for accounts)

Render's own free database is deleted 30 days after you create it (Render docs, checked 14 Nov 2026), so it is
not good for real users. Use a free PostgreSQL from another company. Two common choices are Neon (neon.tech) and
Supabase (supabase.com). Check their current free terms before you choose.

1. Create a free account on the service you chose, and create a PostgreSQL database.
2. Copy the connection string. It starts with `postgresql://`.
3. Open https://dashboard.render.com, open the service `nexuz`, open the tab Environment.
4. Add a variable: key `DATABASE_URL`, value = the connection string. Save. Render restarts the site.
5. Open https://nexuz-vtcb.onrender.com/en/register and create a test account. If it works, the database works.
   Nexuz creates its tables by itself the first time.

Law check (important): Uzbekistan has rules about storing personal data of its citizens (emails count). Ask a
lawyer if a database outside Uzbekistan is allowed for your case. I am not a lawyer.

## Part 3. Other settings on Render (tab Environment)

| Key | What to write |
|---|---|
| `CONTACT_EMAIL` | your public email, shown on the Privacy and Terms pages |
| `ADMIN_TOKEN` | a long secret you invent (30+ random letters and digits). Keep it private. |
| `PROXY_HOPS` | already `3` in render.yaml. Check it below. |

Check PROXY_HOPS (so the "5 uses a day for guests" limit sees your real IP address). In PowerShell:
```
Invoke-RestMethod -Uri https://nexuz-vtcb.onrender.com/api/admin/ip -Headers @{ "X-Admin-Token" = "YOUR_ADMIN_TOKEN" }
```
Look at `client_ip`. Compare it with your real address (search "what is my ip" in Google). If they are different,
change `PROXY_HOPS` to 1, 2 or 4 and test again until it matches.

## Part 4. Google Search Console

1. Open https://search.google.com/search-console and sign in with your Google account.
2. Click "Add property". Choose "URL prefix" (the right box). Write `https://nexuz-vtcb.onrender.com/` and continue.
   (Do not choose "Domain": it needs DNS settings, and you cannot change DNS of onrender.com.)
3. Choose the verification method "HTML tag". Google shows a line like
   `<meta name="google-site-verification" content="ABC123...">`. Copy ONLY the part inside `content="..."`.
4. On Render, tab Environment, add: key `GOOGLE_SITE_VERIFICATION`, value = that copied part. Save and wait until
   Render finishes restarting (1 to 3 minutes).
5. Go back to Search Console and click "Verify".
6. In the left menu click "Sitemaps". Write `sitemap.xml` and click "Submit".
7. Google needs days or weeks to show pages in search. This is normal.
When you buy your own domain later, add it as a new property and change `SITE_URL` on Render.

## Part 5. Give Premium by hand (while payments are off)

For a person who paid you in another way (bank transfer, Telegram). Premium is added after the current end date.
In PowerShell (30 days for person@example.com):
```
Invoke-RestMethod -Method Post -Uri https://nexuz-vtcb.onrender.com/api/admin/premium `
  -Headers @{ "X-Admin-Token" = "YOUR_ADMIN_TOKEN" } -ContentType "application/json" `
  -Body '{"email": "person@example.com", "days": 30}'
```
`days: 0` removes Premium. On your own computer you can also use `python -m app.admin users`,
`python -m app.admin grant person@example.com 30` (this works only with your local database).

## Part 6. Payments with Click and Payme (built, but switched OFF)

What is built: the order table, the "Pay" buttons on the Pricing page, and the server parts that Click and Payme
call. They switch on by themselves when ALL the keys of a provider are in the Render environment.

What is NOT done, and why:
- I could not test it with the real Click or Payme test servers. The code follows their public documents and my
  own tests, but you MUST test every step in their sandbox before real money.
- Payme works only with legal entities (IP, OOO and so on, from Payme's own documents). Click also needs a
  contract. You probably need a registered business first.
- Uzum is NOT built. I could not find its technical documents. Send me them when you have a contract.
- Refunds are by hand. If Payme asks to cancel a paid order, our server answers "cannot cancel".

When you have a contract:
1. Give the provider these addresses (use your real site address):
   - Click: Prepare `https://nexuz-vtcb.onrender.com/api/pay/click/prepare`, Complete `https://nexuz-vtcb.onrender.com/api/pay/click/complete`
   - Payme: `https://nexuz-vtcb.onrender.com/api/pay/payme`
2. Put the keys in Render, tab Environment: Click `CLICK_SERVICE_ID`, `CLICK_MERCHANT_ID`, `CLICK_SECRET_KEY`;
   Payme `PAYME_MERCHANT_ID`, `PAYME_KEY` (and `PAYME_TEST` = `1` while you test in Payme's test mode).
3. Set the price in `PREMIUM_PRICE_SUM` (soums for 30 days).
4. Run all the provider's sandbox tests. Send me any error text and I fix it.
5. The Terms and Privacy pages change by themselves when a provider is on (they start to talk about paying).
   Ask a lawyer to read them before you sell anything.

---

## Part 7 (version 0.8.0). Email, analytics, Cloudflare, uptime

Everything in this part is **optional and OFF until you set the variables**. The site works the same without them.
Add variables on Render: your service, tab **Environment**. After you save, Render restarts the site.

### 7.1 Email: confirm email and "Forgot password" (Resend)
1. Make an account on https://resend.com (free plan).
2. Resend, left menu **API Keys**, **Create API Key**, permission "Sending access". Copy the key (starts with `re_`).
3. On Render add `RESEND_API_KEY` = that key.
4. Test first with the default sender `onboarding@resend.dev`: Resend only lets it send to the email you used to sign up to Resend. So register on your site with **that** email.
5. For all users you need your own domain: Resend, **Domains**, add it and copy the DNS records into Cloudflare (7.3). Then add `EMAIL_FROM` = `Nexuz <hello@yourdomain.uz>`.
6. What changes when email is ON: new accounts must confirm their email (they can still use the tools, but **cannot pay for Premium until confirmed**); the login page gets a working "Forgot your password?"; after a password reset the account is signed out on all devices. Old accounts count as confirmed.

### 7.2 Analytics (PostHog, no cookies)
1. Make an account on https://posthog.com, choose the **EU** cloud (or US) and create a project.
2. Copy the **Project API key** (starts with `phc_`). On Render add `POSTHOG_KEY` = that key. If you chose the US cloud also set `POSTHOG_HOST` = `https://us.i.posthog.com`.
3. What it counts: page views, and the **name** of the tool that was used (`tool_done`), and sign-ups. Never files, texts or file names. It sets no cookie and respects "Do Not Track". The Privacy page already says this.

### 7.3 Your own domain and Cloudflare
1. Buy a domain (for example a `.uz` one from a local registrar, or any other).
2. Make a free account on https://cloudflare.com, **Add a domain**, and at the registrar change the name servers to the two that Cloudflare shows.
3. Render, your service, **Settings, Custom Domains**, add `www.yourdomain.uz` (and the bare domain). Render shows a CNAME target.
4. Cloudflare, **DNS**: add the CNAME record that Render asked for. For the first test set the cloud to "DNS only" (grey), wait until Render says "verified", then switch it to "Proxied" (orange).
5. Cloudflare, **SSL/TLS**: set the mode to **Full (strict)**.
6. On Render change `SITE_URL` to `https://www.yourdomain.uz` (canonical links, sitemap and the email links use it).
7. Search Console: add the new address and send the new sitemap.

### 7.4 Keep Render awake (free, takes 3 minutes)
Render free sleeps after about 15 minutes. Make an account on https://uptimerobot.com, **Add New Monitor**, type HTTP(s), URL `https://YOUR-SITE/health`, interval 5 minutes.

### 7.5 New safety rules
* The site now sends safety headers and a Content-Security-Policy. If you ever add a new script from another website, it will be blocked until you allow it in `app/security.py`.
* `MAX_BUSY` (default 3): at most this many PDF requests work at the same moment; the next ones get "server is busy" instead of crashing the site.
* GitHub now runs all tests on every push (tab **Actions** in your repository).

---

## Part 8 (version 0.9.0). PDF to Word, Excel and PowerPoint (written in C)

Three new tools: `pdf-to-word`, `pdf-to-excel`, `pdf-to-powerpoint`. The PDF is read by PyMuPDF (text, headings, tables) and the
new file is written by the **C program in `c/`** (see `c/README.md`).

What is kept: the text in reading order, headings (guessed from bigger letters), tables (Excel). What is not kept: pictures, colours,
exact layout. A scanned PDF has no text, so the tools tell the visitor that.

### 8.1 On your computer
The tools need the compiled program. Without it they answer "not available" and everything else works.
1. Install a C compiler on Windows: MSYS2 / MinGW-w64 (`gcc --version` must work in PowerShell), or use WSL.
2. In PowerShell, in the project folder:
   ```powershell
   mkdir bin -Force
   gcc -O2 -std=gnu99 -o bin\nexoffice.exe c\main.c c\buf.c c\xml.c c\deflate.c c\zip.c c\docx.c c\xlsx.c c\pptx.c
   ```
3. `pytest` now also runs the C tests (without a compiler they are skipped, not failed).

### 8.2 On Render
`render.yaml` now builds the C program in the build step. **If you typed the Build Command in the Render dashboard** (Settings, Build Command),
replace it with:
```
pip install -r requirements.txt && (mkdir -p bin && cc -O2 -std=c99 -D_POSIX_C_SOURCE=200809L -o bin/nexoffice c/*.c || echo "C build skipped")
```
After the deploy open `/en/pdf-to-word` and convert a PDF. If it says "not available", open the deploy log and look for the line
`C build skipped`: the C compiler was missing or failed there. The rest of the site is not affected.

### 8.3 Limits
Word 300 pages, PowerPoint 150 pages, Excel 60 pages (finding tables is slow). The C program stops at 16 MB of text and 40 seconds,
and uses at most 1 GB of memory. These tools share the daily operation count and the "server is busy" gate with the PDF tools.
