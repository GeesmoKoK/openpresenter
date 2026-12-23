# Web control and API

Off by default. Turn it on in Settings ▸ Network, then open `http://127.0.0.1:50001/`, or View ▸ Web Control.

- Without LAN access, only the computer that runs OpenPresenter can connect.
- LAN access works only when a password is set. After that every request needs it (HTTP Basic, any user name).
- The connection is not encrypted. Use LAN access only on a network you trust.
- Answers contain names, states and the text of the live and next slides, never file paths or whole documents.

Commands from scripts need the header `X-OpenPresenter-Request: 1` (or a password).

`{id}` is a uuid, a name (percent-encoded) or a position from 0. Commands answer `204`, everything else is JSON.
All of them are `GET` unless noted.

| Path | |
|---|---|
| `/version` | |
| `/v1/trigger/next`, `previous`, `media/next`, `media/previous`, `audio/next` | |
| `/v1/libraries`, `/v1/library/{id}` | lists |
| `/v1/library/{id}/{presentation}/trigger`, `…/{presentation}/{slide}/trigger` | |
| `/v1/presentation/active`, `focused`, `{uuid}`, `slide_index` | |
| `/v1/presentation/{active, focused or uuid}/{slide}/trigger` | |
| `/v1/announcement/active`, `slide_index`, `/v1/announcement/active/trigger`, `…/active/{next, previous or slide}/trigger` | the announcement on air |
| `/v1/playlists`, `/v1/playlist/{id}`, `/v1/playlist/{id}/trigger`, `/v1/playlist/{id}/{item}/trigger` | |
| `/v1/clear/layer/{layer}` | `slide` `media` `props` `messages` `announcements` `audio` `video_input` |
| `/v1/clear/groups`, `/v1/clear/group/{id}/trigger` | |
| `/v1/macros`, `/v1/macro/{id}/trigger` | |
| `/v1/props`, `/v1/prop/{id}/trigger`, `clear` | |
| `/v1/messages`, `/v1/message/{id}/trigger`, `clear` | `POST` a trigger with `[{"name": "Token", "text": {"text": "Value"}}]` to fill in tokens |
| `/v1/timers`, `/v1/timers/current`, `/v1/timers/{start, stop or reset}` | |
| `/v1/timer/{id}/{start, stop or reset}`, `/v1/timer/{id}/increment/{seconds}` | |
| `/v1/looks`, `/v1/look/current`, `/v1/look/{id}/trigger` | |
| `/v1/stage/message` | `GET`, `PUT` a JSON string, `DELETE` |
| `/v1/stage/layouts`, `screens`, `layout_map`, `/v1/stage/screen/{id}/layout/{id}` | |
| `/v1/status/slide`, `layers`, `screens` | |
| `/v1/status/audience_screens`, `stage_screens` | `GET`, `PUT` `true` or `false` |
| `/v1/transport/{presentation, announcements or audio}/play`, `pause`, `current`, `skip_backward/{s}`, `skip_forward/{s}`, `go_to_end` | |
| `/v1/transport/{presentation, announcements or audio}/time` | `GET`, `PUT` seconds |
| `/v1/find_my_mouse` | |
