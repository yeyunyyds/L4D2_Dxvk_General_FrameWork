# F7 depth-to-camera correlation (diagnostic, not a certification)

Three actual F7 D24 samples: serial 1/46/91; all copied/fenced/returned,
private image retired 3/3. Frame 1->2 changed 16/25 tile means and
3 tile coverage counts; frame 2->3 0/25 changes, including all 25
depth means exactly matching. Cannot tell stationary view from
unrefreshed depth without independent camera evidence.

At the existing three F7 Host commands, use D3D9 GetTransform to
query D3DTS_VIEW and D3DTS_PROJECTION without GPU submission, source
pixel access, new x86 hook or extra expensive image copies. Validate
finite matrices and common affine/perspective shape; compare raw
16-float matrices between captures and log digests/maximum absolute
change rather than raw memory or camera coordinates. Match matrix delta
to the existing 5x5 D24 tile delta.

Important: fixed-function D3D state may NOT represent actual scene
shader matrices. Keep `shader_camera_verified=0` and
`world_geometry_verified=0` regardless of whether matrices change.
If the candidate is identity or static when depth changes, we must
locate a properly grounded shader/engine camera producer next.
No FSR3, velocity estimation or reprojection is authorized.
