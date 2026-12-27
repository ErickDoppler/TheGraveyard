# The headset

What is done, and where, for whoever changes it.

- **Time.** In the headset the world is stepped by the difference of the frames' predicted display times (`vr::displayTimeNs`), never by the loop's own clock.
- **Positions.** `Eye` keeps the camera (`anchor`) and the head's few metres from it apart; corners are measured from the camera first. The biplane's place is kept in doubles.
- **Depth** is reversed, in floats, from 10 cm to infinity (`glClipControl`); without that extension, ordinary from 2 m.
- **One eye after the other**, four samples a pixel, at the full size the runtime recommends; shadows and everything worked out for a frame are done once for both. `--onepass` draws both at once (`GL_OVR_multiview2`): the pictures are the same to the pixel, but on an RTX 3080 Ti it was the slower of the two, 19.5 ms against 17.3 for two views of 2080 x 2096 (the cost is in the pixels, not in the drawing calls).
- **One choice for both eyes:** what is seen, how fine it is and the shadows are worked out once, from between the eyes. No effect uses the last frame.
- **Nothing thinner than a pixel:** the wires are widened to one.
- **The help page** hangs on a layer of its own (`vr::sheet`), which the headset itself keeps in place.
- **The monitor** is blanked once and left alone; nothing is mirrored, no vertical sync is waited for.
- **Comfort.** The horizon never tilts. Cameras cut through dark, and do not swing. The edges darken with fast flying and turning (C). R, or both sticks held in for a second, puts the seat straight ahead.
- **Colours.** The shaders write what the eye is to see, so `GL_FRAMEBUFFER_SRGB` stays off.

## Without a headset

`MC_VR_FAKE=1 TheGraveyard.exe --vr --frames 60 --dump out` draws two eyes of 2080 x 2096 and saves them as `out.left.png` and `out.right.png`.
`MC_VR_FAKE_YAW=40` turns the head. `MC_NOVSYNC=1` with `--log file` times it.
