# Math, geometry and culling

**Source trace at `f9934c9`.** Record the coordinate space, units and
representation at each step. An imported position, a composed local pose,
a world bound and a light-view bound are different quantities.

## Geometry and transforms

- [polygon_mesh::flatten](../geometry/mesh/polygon_mesh.cpp) triangulates
  faces as fans from the first corner. The `flat_tri_mesh` overload goes
  through [tri_mesh::flatten](../geometry/mesh/tri_mesh.cpp). It remaps
  combinations of position, normal and UV indices into a shared index
  stream. A UV seam or a hard edge can require more vertices than there
  were positions. Inspect the intermediate streams for malformed faces or
  concave polygons; the outer overload returns `ok` unconditionally here.
- [trs::to_transformation](../math/utility/3d/trs.hpp) sets scale, applies
  quaternion rotation and sets translation. The [glTF importer](../format/gltf/cgltf_module.cpp)
  converts node rotation from `x,y,z,w` to motor's `w,x,y,z` constructor.
  Keep [local pose mixing](architecture.md#from-blender-to-a-world-transform)
  distinct from the visitor's `parent * local` composition.
- [animation_track::evaluate](../scene/component/animation/animation_track.hpp)
  samples only on a changed timestamp. [keyframe_sequence](../math/animation/keyframe_sequence.hpp)
  remaps time before choosing a segment. Keys need not be evenly spaced.
  Check for an empty sequence before evaluation: it reads the first and last
  keys before range validation.

**Timing check:** [time_remap_funk_type::cycle](../math/animation/time_remap_funk.h)
uses unsigned `(t - a) % (b - a)`, not `a + (t - a) % (b - a)`. For
`a=1000, b=4000, t=4500` the expression gives 500, not 1500. This is a
source-level calculation, not evidence that the demo enables this mode.
Check nonzero starts and times before the first key. Never use a zero
period. Distinguish this remap from the [upstream filter and clip](architecture.md#three-clocks-in-the-planet-demo).

## Bounds: follow the box

1. [aabb](../collide/3d/aabb.hpp) takes **max, min** in the two-vector
   constructor. A default box is an empty accumulator, not a point at zero.
   `merge` expands it componentwise. `get_dims()` returns the full size;
   `get_extend()` returns half. Check that extrema are ordered before use.
2. [bounds_component::transform](../scene/component/bounds_component.hpp)
   starts from local coarse bounds, not last frame's world AABB.
   [from_aabb](../collide/3d/transform.hpp) transforms the center with
   homogeneous w=1. The [OBB](../collide/3d/obb.hpp) scales matrix columns
   by the half extents. Despite its name, [get_rotation_matrix](../math/utility/3d/transformation.hpp)
   takes a 3x3 from the transform; do not assume unit columns or reapply scale.
3. `transform_bounds::to_aabb` sums the componentwise absolute values of
   those three scaled axes. Compare `center +/- sum` against min/max over
   the eight transformed **local box** corners. Comparing with actual mesh
   vertices tests tightness, not the same calculation.
4. [trafo_visitor](../scene/visitor/trafo_visitor.cpp) accumulates transformed
   bounds while traversing. For a directional shadow fit, measure the box
   in **light view space** before choosing orthographic width, height and
   near/far. Project the intended corners back to clip space as a check.

## Camera and visibility

[generic_camera](../gfx/camera/generic_camera.cpp) uses vertical FOV and
`w/h` for perspective. `look_at(pos, up, at)` takes a target, not a direction.
`update_view_matrix` rebuilds the cached frustum. The projection builders
update the projection but do not themselves call that rebuild. If visibility
differs after a resize or FOV change, compare `get_frustum()` with a fresh
frustum from the same view and projection before blaming the GPU.

[frustum::contruct_planes_from](../math/primitive/3d/frustum.hpp) uses
`proj * view` and clip Z in `[-w,+w]`. Normals point outwards; inside means
`n.dot(p) + d <= 0`. Invalid planes are zeroed. `points(out)` returns false
without replacing the output on failure. Corners 0-3 are near, 4-7 far,
each ordered bottom-left, top-left, top-right, bottom-right. Do not feed
the HLSL raster-depth conversion back into CPU culling.

[Frustum hit tests](../collide/3d/hit_test.hpp) use the math frustum.
A point on a plane counts as inside. The sphere and box tests are conservative:
reject `outside`, keep `intersect`, and skip child tests for `inside` only
when the parent encloses those children. Plane overlap is not an exact
polyhedron intersection test. A ray starting inside returns the exit;
`t` is a distance only for a unit direction. Check the result enum, not
just `t == 0`.

**Suggested controls:** compare a stationary and a moving camera, then
use a second observer to draw the first camera's frustum and the same
accepted object list. Test a boundary point, a tangent volume, a parallel
ray and a rotated non-uniformly scaled box before tuning a large scene.
