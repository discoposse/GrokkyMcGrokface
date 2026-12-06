# Face and motion gallery

[Back to the guide](README.md)

These GIFs come from the same drawing code as the firmware ([`firmware/include/face_render.h`](../firmware/include/face_render.h)), rendered on a desktop with `tools/sim`. They match what the board shows at 280x240.

## Faces

| | | |
| --- | --- | --- |
| <img src="faces/idle.gif" width="210" alt="idle"><br>`idle`<br>`./grokface idle` | <img src="faces/thinking.gif" width="210" alt="thinking"><br>`thinking`<br>`./grokface thinking` | <img src="faces/working.gif" width="210" alt="working"><br>`working`<br>`./grokface working` |
| <img src="faces/waiting_on_you.gif" width="210" alt="waiting_on_you"><br>`waiting_on_you`<br>`./grokface waiting_on_you` | <img src="faces/done.gif" width="210" alt="done"><br>`done`<br>`./grokface done` | <img src="faces/celebrate.gif" width="210" alt="celebrate"><br>`celebrate`<br>`./grokface celebrate` |
| <img src="faces/error.gif" width="210" alt="error"><br>`error`<br>`./grokface error` | <img src="faces/sleeping.gif" width="210" alt="sleeping"><br>`sleeping`<br>`./grokface sleeping` | <img src="faces/confused.gif" width="210" alt="confused"><br>`confused`<br>`./grokface confused` |
| <img src="faces/oooh.gif" width="210" alt="oooh"><br>`oooh`<br>`./grokface oooh` | <img src="faces/smug.gif" width="210" alt="smug"><br>`smug`<br>`./grokface smug` | <img src="faces/stare.gif" width="210" alt="stare"><br>`stare`<br>`./grokface stare` |
| <img src="faces/grin.gif" width="210" alt="grin"><br>`grin`<br>`./grokface grin` | <img src="faces/nervous.gif" width="210" alt="nervous"><br>`nervous`<br>`./grokface nervous` | <img src="faces/blank.gif" width="210" alt="blank"><br>`blank`<br>`./grokface blank` |
| <img src="faces/excited.gif" width="210" alt="excited"><br>`excited`<br>`./grokface excited` | <img src="faces/smirk.gif" width="210" alt="smirk"><br>`smirk`<br>`./grokface smirk` |  |

## Motions

| | | |
| --- | --- | --- |
| <img src="faces/motion_whoosh.gif" width="210" alt="whoosh"><br>`whoosh`<br>`./grokface excited --motion whoosh` | <img src="faces/motion_slide.gif" width="210" alt="slide"><br>`slide`<br>`./grokface idle --motion slide` | <img src="faces/motion_slideout.gif" width="210" alt="slideout"><br>`slideout`<br>`./grokface excited --exit slideout` |
| <img src="faces/motion_shake.gif" width="210" alt="shake"><br>`shake`<br>`./grokface motion shake` | <img src="faces/motion_bounce.gif" width="210" alt="bounce"><br>`bounce`<br>`./grokface grin --motion bounce` | <img src="faces/motion_lean.gif" width="210" alt="lean"><br>`lean`<br>`./grokface smug --motion lean` |
| <img src="faces/motion_nod.gif" width="210" alt="nod"><br>`nod`<br>`./grokface motion nod` |  |  |

Rebuild them after changing the drawing code.

```bash
python3 tools/sim/render_previews.py /tmp/grokface-previews --docs
```


## Status board

The relay drives these. Line 1 is the bot name, line 2 is the status.

| | | |
| --- | --- | --- |
| <img src="status/status_needs_you.gif" width="210" alt="needs you"><br>needs you | <img src="status/status_error.gif" width="210" alt="error"><br>error | <img src="status/status_working.gif" width="210" alt="working"><br>working |
| <img src="status/status_done.gif" width="210" alt="done"><br>done | <img src="status/status_idle.gif" width="210" alt="idle summary"><br>idle summary | <img src="status/status_tap_ack.gif" width="210" alt="tap to ack"><br>tap to ack |

The status GIFs come out of the same `render_previews.py --docs` run and land in `docs/status/`.
