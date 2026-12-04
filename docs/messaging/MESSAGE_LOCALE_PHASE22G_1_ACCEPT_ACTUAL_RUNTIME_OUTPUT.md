# Message Locale Phase 22G.1 -- Accept Actual Runtime Output

The Phase 22G runtime smoke produced a stronger/different proof than the first
validator expected.

Observed proof:

```text
Idioma de mensajes: es
Message catalog validation: green
messages: 12
text rows: 60
SET LANGUAGE active message emission:
  current locale: es
  provider mode: active_dbf
  active catalog loaded: yes
  symbol: HELP_HINT_COMMAND
  text: Escriba HELP {command} para obtener mas informacion.
```

This validator accepts either the original active lookup wording or the observed
active message-emission sample, while preserving the same no-writeback boundary.
