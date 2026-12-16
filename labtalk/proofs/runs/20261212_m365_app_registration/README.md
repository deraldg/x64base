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

## Second capture (new "Preview" Authentication page), 2026-12-13 PT

File: `entra-authentication-redirect-preview-20261213.png`

Captured by the owner later the same evening, after S1 through S4 had run live. Microsoft
had switched the page to its new "Authentication (Preview)" layout, which splits it into
three tabs: Redirect URI configuration, Supported accounts, and Settings. The shot shows the
Redirect URI configuration tab, with the same single entry as the first capture:

- Platform: Mobile and desktop applications.
- Redirect URI: `https://login.microsoftonline.com/common/oauth2/nativeclient`.

It shows that the registration the live runs used is still in place and unchanged.

Redaction: cropped to the page body. The browser tabs, address bar (application and object
IDs), bookmarks bar, and the portal header (signed-in account and directory name) were
removed; nothing else was edited. The blue dot near the top is the owner's mouse cursor
highlight.

## Third capture (Settings tab), 2026-12-13 PT

File: `entra-authentication-settings-preview-20261213.png`

Same page, Settings tab, same redaction as the second capture. It shows:

- Allow public client flows: Enabled. This is the toggle the device-code flow needs (without
  it Microsoft answers AADSTS70002, helper exit 9). It is now shown directly, not only
  inferred from the runs.
- Enable Live SDK support: Enabled. M365 does not use the Live SDK; the toggle is shown here
  as found, for the record.
- Web and SPA settings: hidden, because the app has no Web or SPA redirect URI (it is a
  public client only).
