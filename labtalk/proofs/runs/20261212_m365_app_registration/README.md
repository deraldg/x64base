# M365 Entra app registration evidence (AIF-199)

Captured by the owner on Grimwood, 2026-12-13 PT, from the Microsoft Entra admin
portal (Azure portal, App registrations > x64base Dottalkpp > Authentication).

What the screenshot shows:

- App: "x64base Dottalkpp" (public client; client ID `1d547f4e-f063-4165-a0e2-4ddb06fa406b`,
  as committed in `dottalkpp/tools/m365/m365_app.json`; the ID is not shown in the crop).
- Platform: Mobile and desktop applications.
- Redirect URI: `https://login.microsoftonline.com/common/oauth2/nativeclient`.

This is the registration state under which the S1 sign-in
(`../20261212_m365_s1_windows.txt`) and S2 (`../20261212_m365_s2_cloud.txt`) were run.
"Allow public client flows" = Yes is on the Settings tab, not in this view; the device-code
flow starting (no AADSTS70002) is the runtime evidence for it.

Redaction: the image is cropped to the page body. The browser tabs, address bar (object
ID), bookmarks bar, signed-in account and directory name were removed; nothing else was
edited.

File: `entra-authentication-redirect.png`
