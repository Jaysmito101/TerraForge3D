# Custom Inspector JSON schema

Files in this directory define the values, widgets, layout, and optional
external schema metadata for `CustomInspector`. Each inspector has a stable
folder entrypoint at `Data/inspectors/<Name>/Inspector.json`; fragments live
beside that entrypoint and may be reused by generators, filters, and renderer
settings.

The current layout is intentionally domain-oriented:

```text
inspectors/
  Common/
    Noise.json
  BaseNoise/
    Inspector.json
    Noise.json
    Octaves.json
    Blend.json
  CalculatedMask/
    Inspector.json
    Mask.json
    Algorithms/
      HeightRange.json
      SlopeRange.json
      ...
    Parameters/
      Common/
        Range.json
        EdgeFeather.json
      Terrain/
      Spatial/
      Pattern/
      Noise.json
  Filters/
    Inspector.json
    Denoise/
      BoxBlur.json
      GaussianSmooth.json
      ...
    Shaping/
      Curve.json
      Flatten.json
      ...
```

Keep `Inspector.json` as the only runtime entrypoint. Include section objects
inside `Sections` and parameter arrays inside `Params`; do not nest inspector
sections inside other sections.

`Filters/Inspector.json` is a catalog entrypoint. It includes one complete
filter definition per `Sections` item. A filter definition separates its
runtime execution description from the UI metadata in `Runtime` and
`Inspector`; the generic `CustomInspector` only consumes the latter.

## Top-level document

```json
{
  "Description": "Short help text for the inspector.",
  "ShowResetButton": true,
  "Schema": { "properties": {} },
  "Params": [],
  "Sections": [],
  "Buttons": [],
  "WidgetOrder": [],
  "Presets": []
}
```

All fields are optional. `ShowResetButton` defaults to `true`. `Params` and
`Buttons` may be placed at the root or inside a section. `ID` and other
metadata may be consumed by the owning generator, but are not layout controls
interpreted by `CustomInspector` itself.

### Sections

`Sections` is an ordered array. Each section supports:

| Field | Type | Meaning |
| --- | --- | --- |
| `Name` | string | Stable section identifier; defaults to `Section`. |
| `Label` | string | Visible heading; defaults to `Name`. |
| `Description` | string | Section help text. |
| `Collapsible` | bool | Whether the section can be collapsed. |
| `DefaultOpen` | bool | Initial open state; defaults to `true`. |
| `Params` | array | Values/widgets in the section. |
| `Buttons` | array | Actions displayed in the section. |
| `CustomData` | JSON value | Opaque owner metadata; `CustomInspector` stores it but does not interpret it. Calculated masks read `Shader`, and `UsesTerrainMips: false` for algorithms that only read the full-resolution terrain. |

## Parameters

Every parameter creates one stored value and, unless hidden, one widget:

```json
{
  "Name": "Strength",
  "SerializedName": "Strength",
  "Type": "Float",
  "Default": 1.0,
  "Widget": "Slider",
  "Constraints": [0.0, 2.0],
  "Sensitivity": 0.01,
  "Label": "Strength",
  "Description": "Scales the effect.",
  "Tooltip": "Displayed when hovering the control.",
  "ShaderUniform": "u_Strength",
  "Visible": true,
  "Conditions": [{ "Name": "Mode", "Values": [0, 2] }]
}
```

| Field | Type | Meaning |
| --- | --- | --- |
| `Name` | string | Runtime value key and default widget variable name. |
| `SerializedName` | string | Optional save/schema key; defaults to `Name`. |
| `Type` | string | Stored value type; see the type table below. Defaults to `Float`. |
| `Default` | type-dependent | Initial value. If omitted, a zero/empty value is used. |
| `Widget` | string | UI widget; defaults to `Input`. |
| `Label` | string | Visible label; defaults to `Name`. |
| `Description` | string | Fallback tooltip/help text. |
| `Tooltip` | string | Tooltip; takes precedence over `Description`. |
| `Visible` | bool | `false` creates the value but hides its widget. |
| `Constraints` | number array | `[min, max]`, optionally `[c, d]`; numeric widgets use the first pair. |
| `Sensitivity` | number | Drag/slider/seed step size. |
| `Options` | string array | Dropdown labels. |
| `OptionValues` | integer array | Optional dropdown values, in the same order as `Options`. |
| `ShaderUniform` | string | Explicit shader uniform. An empty string disables binding. |
| `Conditions` | object array | Multiple visibility conditions. |
| `Count` | integer | `FloatArray` length when no default array is supplied. |
| `PointCount` | integer | Initial point count for `Path` or `Curve`. |
| `BitDepth` | integer | Texture default loading uses 16-bit mode when `>= 16`. |

### Value types

| `Type` | JSON default/state form | Notes |
| --- | --- | --- |
| `Int` | integer | Integer value. |
| `Float` | number | Floating-point value. |
| `Bool` | boolean | Checkbox-compatible value. |
| `String` | string | Text or path-like value. |
| `Vector2` | `[x, y]` | Two-component vector. |
| `Vector3` | `[x, y, z]` | Three-component vector. |
| `Vector4` | `[x, y, z, w]` | Four-component vector. |
| `FloatArray` | number array | Fixed to the configured/default length. |
| `Texture` | string path or empty | Loaded texture reference. |
| `Path` | `[[x, y], ...]` | Up to 16 points; at least one point. |
| `Curve` | `[[x, y], ...]` | Up to 16 points; at least two points. |

### Widget types

Supported names are `Slider`, `Drag`, `Color`, `Texture`, `Path`, `Curve`,
`Octaves`, `Button`, `Checkbox`, `Input`, `Seed`, `Dropdown`, `Separator`,
`NewLine`, and `Text`. `Separator`, `NewLine`, and `Text` are layout/display
widgets; value widgets should normally match the parameter type. `Dropdown`
uses `Options` as labels and `OptionValues` as the stored integer values.
`Octaves` is the array-oriented control used by noise settings.

By default shader binding uses `u_` plus `Name`. Use `ShaderUniform` when the
uniform differs, or `"ShaderUniform": ""` to disable it. `Path` additionally
publishes a `<uniform>Count` integer when bound.

## Conditions

Conditions compare another integer-like value. Each condition passes when its
current value matches one of the listed values; when multiple conditions are
present, all conditions must pass before the widget is shown:

```json
"Conditions": [
  { "Name": "MaskType", "Values": [2, 20] },
  { "Name": "NoiseAlgorithm", "Values": [1, 3] }
]
```

Use integer values from the controlling parameter. For option-backed values,
catalog/metadata preprocessing may translate symbolic names to those integers
before the inspector is loaded. Conditions are UI visibility rules; they do not
remove the value from saved state or shader metadata.

## Buttons, order, presets, and custom schema

Buttons use `Action`, optional `Label`, and optional `Description`/`Tooltip`:

```json
"Buttons": [
  { "Action": "ResetRecommended", "Label": "Reset recommended" }
]
```

`WidgetOrder` is an array of widget labels or parameter names. Unlisted widgets
are appended in their existing order. `Presets` contains named value sets:

```json
"Presets": [
  {
    "Name": "Soft",
    "Label": "Soft response",
    "Description": "A gentler preset.",
    "Values": { "Strength": 0.5 }
  }
]
```

`Name` is required and must not be `Default`; `Values` must be an object and
may use either runtime names or `SerializedName` keys. Invalid or duplicate
presets are skipped. The built-in `Default` entry always means reset to the
declared defaults.

`Schema` is optional JSON Schema metadata merged into the schema generated from
the inspector values. Use it for read-only fields, titles/descriptions, or
domain-specific constraints that the generic value/widget mapping cannot
express. It does not create an inspector control by itself.

`BuildSchema()` emits an object schema: root-level parameters become root
properties, section parameters are nested under their section `Name`, vectors
become objects with required `X`/`Y`/`Z`/`W` fields, dropdowns emit `enum` and
`x-enumNames`, and numeric constraints become `minimum`/`maximum`. The custom
`Schema` object is deep-merged over that generated schema, so it can add or
refine fields without duplicating the inspector definition.

### Renderer looks

The Look dropdown in the renderer settings reads `Looks/Presets.json`, which uses
the same preset format. To add a look, append an entry:

```json
{
  "$include": "./Base.json",
  "Name": "Overcast",
  "Label": "Overcast",
  "Description": "Soft gray light.",
  "Values": { "Lights.Sun.Intensity": 1.2, "Image.Contrast": 1.1 }
}
```

Names start with `Terrain`, `Lights`, `Sky`, or `Image`. `Base.json` lists every
setting that looks control, so an entry only needs the values that differ from it.

## Includes

Inspector files support the same `$include` directive as API schemas:

```json
{
  "$include": "Common/NoiseParams.json",
  "Sections": [
    { "$include": "Sections/Blend.json" }
  ]
}
```

For inspector metadata, paths are relative to the file containing the include.
Included objects are recursively merged, local fields override included fields,
and an included array used as an array item is flattened. Missing files,
invalid JSON, and cycles are errors. Resolve includes before relying on
`Sections`, `Params`, or `WidgetOrder` structure.

## Comments

Every JSON file here and the themes in `styles/` accept `//` and `/* */` comments.
The parser drops them, so text for the user belongs in `Description`.
Trailing commas are still errors.

The formatter can move a comment to a neighboring entry. These places are safe:

- the first line inside `{`, for a note on the whole step;
- above an entry, with a blank line before the comment;
- at the end of a line in a list of plain values, such as `Fields`.

## Filter metadata and execution

Filters are data-defined GPU operations. The filter catalog registers their
identity, steps, and inspector controls. One runner executes every definition,
from a single-pass blur to a river simulation, so adding a filter does not
require C++.

The files are split by responsibility:

```text
Data/
  inspectors/
    Filters/
      Inspector.json                 # filter catalog entrypoint
      Denoise/BoxBlur.json            # one filter definition
      Shaping/Curve.json
  shaders/
    generation/filters/
      common/                         # shared field and merge shaders
      denoise/box_blur/blur.glsl      # filter shader
      shaping/curve/curve.glsl
```

The catalog includes definitions explicitly:

```json
{
  "ID": "filters",
  "Name": "Filter catalog",
  "ShowResetButton": false,
  "Sections": [
    { "$include": "./Denoise/BoxBlur.json" },
    { "$include": "./Shaping/Curve.json" }
  ]
}
```

The include path is relative to `Filters/Inspector.json`. The filter catalog
resolves these entries before constructing `BiomeFilterDefinition` objects.
The filter `ID` is the stable saved-project identifier; change its display
`Name` freely, but do not rename `ID` after users have saved projects with it.

### Filter definition schema

```json
{
  "ID": "gaussian_smooth",
  "Name": "Gaussian Smooth",
  "Category": "Denoise",
  "Description": "Short help text shown above the filter controls.",

  "Runtime": {
    "Steps": [
      {
        "Repeat": "Smoothing.Iterations",
        "Steps": [
          {
            "Shader": "generation/filters/denoise/gaussian_smooth/blur",
            "Uniforms": { "u_Axis": 0, "u_Radius": "Smoothing.Radius" }
          },
          {
            "Shader": "generation/filters/denoise/gaussian_smooth/blur",
            "Uniforms": { "u_Axis": 1, "u_Radius": "Smoothing.Radius" }
          }
        ]
      }
    ]
  },

  "Inspector": { "Sections": [] }
}
```

| `Runtime` entry | Meaning |
| --- | --- |
| `Steps` | Required. What the filter does, from top to bottom. |
| `Uniforms` | Optional. Shader values shared by every step. See [Uniform bindings](#uniform-bindings). |
| `Guide` | Optional. Gives the filter a guide mask and names what it controls, for example `"Rainfall"`. See [Guide mask](#guide-mask). |
| `Fields` | Optional. Extra textures by name, for example `{ "Water": "RG32F" }`. |
| `Resolution` | Optional. Size of the `Fields` grid. Zero, or a value above the terrain resolution, uses the terrain resolution. |
| `Defaults.MergeMode` | `Override`, `Add`, `Subtract`, `Multiply`, or `Blend` (default). |
| `Statistics.NeedsMinMax` | Computes the field minimum and maximum before the filter runs. |
| `Statistics.NeedsHistogram` | Also computes the histogram and its percentiles. |
| `Statistics.RequestedPercentileParameter` | Inspector path whose value supplies one extra percentile, for example `Level.Target`. |

#### Steps

There are three kinds of step:

| Step | Meaning |
| --- | --- |
| `{ "Shader": ... }` | A pass: runs a shader once. |
| `{ "Repeat": ..., "Steps": [...] }` | A loop: runs its steps several times. |
| `{ "Repeat": ..., "Shader": ... }` | A loop around one pass. |
| `{ "Interval": ..., "Steps": [...] }` | A group: runs its steps on some rounds of the loop around it. See [Groups](#groups). |

**A loop builds on itself.** Each round starts from what the previous round
left behind. Only a new run of the filter starts again from `Input`.

The system provides two fields. `Input` is the terrain entering the filter and
is read-only. `Output` starts as `Input`, and at least one pass must write it.
After the last step, the runner merges `Output` with `Input`, using the
`Strength`, `Merge mode`, and mask that every filter has. Do not add those
controls to `Inspector.Sections`.

A pass that names no fields reads the latest `Output` and writes the next one.
That is all an ordinary filter needs.

#### Fields

A filter that tracks more than one quantity declares `Fields` and names what
each pass uses:

```json
"Resolution": "Grid.Detail",
"Fields": { "Bed": "RG32F", "Water": "RG32F", "Flux": "RGBA16F" },
"Steps": [
  { "Shader": "generation/filters/erosion/common/initialize", "Reads": ["Input"], "Writes": ["Bed"] },
  { "Shader": "generation/filters/erosion/runoff/rain", "Writes": ["Water"] },
  {
    "Repeat": "Erosion.Iterations",
    "StepsPerIterationAt512": 4,
    "Steps": [
      { "Shader": "generation/filters/erosion/runoff/flow", "Reads": ["Bed", "Water"], "Updates": ["Flux"] },
      { "Shader": "generation/filters/erosion/runoff/transport", "Reads": ["Flux"], "Updates": ["Bed", "Water"] },
      { "Shader": "generation/filters/erosion/runoff/banks", "Reads": ["Bed", "Water"], "Writes": ["Bed"], "Every": 4 }
    ]
  },
  { "Shader": "generation/filters/erosion/common/resolve", "Reads": ["Input", "Bed"], "Writes": ["Output"] }
]
```

Fields start at zero. The formats are `R16F`, `R32F`, `RG16F`, `RG32F`,
`RGBA16F`, `RGBA32F`, `R8UI`, and `R32UI`.

| Pass entry | Meaning |
| --- | --- |
| `Shader` | Path below `Data/shaders`, without `.glsl`. |
| `Reads` | Up to four fields, bound to texture units from zero. |
| `Writes` | Fields the pass replaces, bound to image units from zero. The shader must write every texel. A field can be in `Reads` and `Writes`: the shader reads the old version and writes the new one. |
| `Updates` | Fields changed in place, bound to the image units after `Writes`. The shader can read them through the image. |
| `Uniforms` | Values for this pass only. They override the shared ones. |
| `Every` | Inside a loop only. Runs on the last of every N rounds. |
| `Dispatch` | `Grid` (default) runs one invocation per texel. `Lines` runs one per row or column. The work group size is read from the shader. |
| `Cost` | Work relative to one visit per texel, 1 by default. Raise it for shaders that walk long distances, so the runner submits smaller batches and can cancel in time. |

A pass that writes `Output` covers the terrain grid and changes nothing else.
Every other pass covers the `Resolution` grid. A filter with a `Resolution` must
name the fields of every pass.

| Loop entry | Meaning |
| --- | --- |
| `Repeat` | `4` repeats four times. `{ "First": 16, "Count": 4 }` repeats 16 times when the loop first runs, and 4 times on later runs within the same filter run. `{ "HalveFrom": 64 }` starts with a `u_Stride` of resolution / 64 and halves it on each round down to 1. Counts are clamped to `[0, 4096]`. |
| `StepsPerIterationAt512` | Optional. Runs this many rounds per count on a 512 grid, scaled with the grid size. Needed by explicit flow, whose time step shrinks with the cell. |
| `Every` | As for a pass. On a loop around one pass, it applies to the whole loop. |

`Resolution`, `Repeat`, `Every`, `Cost`, and `Interval` take a whole number, or the
path of an `Int` inspector parameter (`"Erosion.Iterations"`).

Every pass receives `u_Resolution`, `u_TerrainResolution`, `u_Step` (the round of
the outermost loop), `u_Repeat` (the round of the innermost loop), and `u_Stride`.

#### Guide mask

Every filter has a result mask, which limits where the finished result shows. `Guide`
adds a second mask that the simulation itself reads, so its effect can spread past the
painted area: rain on a peak still runs downhill past the paint. A filter with a `Guide` can
read the read-only field `Guide`, which has the size of the terrain. Start with
`erosion/common/guide`, which averages it down to a field of the filter's grid:

```json
"Guide": "Rainfall",
"Fields": { "Rain": "R16F" },
"Steps": [
  { "Shader": "generation/filters/erosion/common/guide", "Reads": ["Guide"], "Writes": ["Rain"] }
]
```

The field is 1 everywhere while the guide is off. A pass that reads `Guide` directly
must check `u_UseGuide` and `u_InvertGuide` itself.

Apply the guide where the effect starts, not to what it adds up to. `Drainage.json`
weights the water that each cell adds *before* counting. Scaling `Area` afterwards would
stop rivers at the edge of the mask, as the result mask already does.

#### Groups

A group refreshes fields that the rest of the loop reads, such as drainage from the
bed. It uses the fields and uniforms of its filter:

```json
{
  "Interval": 48,
  "Steps": [
    { "$include": "../Operators/Drainage.json" },
    {
      "Repeat": { "HalveFrom": 64 },
      "Shader": "generation/filters/erosion/drainage/spread",
      "Reads": ["Area", "Channel"],
      "Writes": ["Channel"]
    }
  ]
}
```

`Interval` works inside a loop only. The group runs on the first round and then on
every Nth. Zero runs it only on the first. `Interval` and `Every` differ on purpose:
a group prepares fields that the first round already needs, while `Every` waits until
N rounds have passed.

#### Shared steps

`Filters/Operators` holds lists of steps that several filters include. The filter must
declare the fields and uniforms they use, under these names:

| File | Fields | Uniforms | Result |
| --- | --- | --- | --- |
| `SpillPasses.json` | `Bed`, `Spill` (`R32F`) | `u_SpillGrade` | `Spill`: the lowest level at which water still drains. |
| `Drainage.json` | The above, `Source` (`R16F`), `Receivers` (`R8UI`), `Area` (`R32UI`) | `u_SpillGrade` | `Receivers`: where each cell drains to. `Area`: how much `Source` drains through it. Read it with `AREA_MASK` and `unitsPerCell()`. |

A missing field is reported as an error. A missing uniform is not:
the shader keeps the value from whichever filter used it last.
The order of the steps matters: directions need the filled surface, and counting needs
the directions.

#### Errors

The configuration is checked when the application starts. A filter with an unknown
entry, field, or parameter, or with a pass that changes a read-only field, is left
out of the catalog, and the log states the reason. A filter whose shader fails to
load passes the terrain through unchanged. A valid filter that computes the wrong
thing, such as writing water into `Output`, cannot be detected.

#### Erosion filters

They start with `erosion/common/initialize`, which converts the terrain to metres in
`Bed` (current height in red, original height in green), and end with
`erosion/common/resolve`. Both need `Statistics.NeedsMinMax`. `resolve` adds only the
height *change* to the original terrain, so a coarse grid does not blur the detail of
a high-resolution terrain. Detail below that grid fades where the erosion smoothed
the ground.

### Shared shader helpers

Every shader can include these from `shaders/common/`. Use them instead of adding a
local hash, constant, or copy of the same function.

| Include | Contents |
|---|---|
| `common/math.glsl` | constants, rotation, fade, unproject |
| `common/color.glsl` | color and tone adjustments, tone curves, conversions |
| `common/hash.glsl` | the only random functions: `tf3d_hash` and `tf3d_hash_to_unit` |
| `common/noise_2d.glsl` | terrain noise and its fractal sums |
| `common/sampling.glsl` | sample sequences, hemisphere samples, tangent frame |
| `common/brdf.glsl` | GGX terms for materials and sky lighting |
| `common/cubemap.glsl` | direction of a cubemap texel |

### Shader contract

Operation shaders should include the shared field helpers:

```glsl
#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../../common/field_common.glsl"

uniform float u_Amount;

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (coordinate.x >= u_Resolution || coordinate.y >= u_Resolution) {
        return;
    }

    float inputValue = sampleInput(coordinate);
    writeOutput(coordinate, mix(inputValue, 1.0f - inputValue, u_Amount));
}
```

`field_common.glsl` provides the standard image bindings and helpers:

| Binding/uniform | Meaning |
| --- | --- |
| `InputData`, texture unit `0` | The field the pass reads. Use `sampleInput`. |
| `OutputData`, image unit `0` | The field the pass writes. Use `writeOutput`. |
| `u_Resolution` | Field width and height. |
| `FieldStatisticsBuffer`, buffer binding `4` | Filled when `Statistics` requests it. |

Texture parameters are bound from texture unit `4`. The runner inserts the memory
barriers between passes. A shader must write every in-bounds pixel.

### Uniform bindings

`Uniforms` maps shader uniform names to constants or inspector values. Text is
always an inspector path: the section name followed by the parameter name.

```json
"Uniforms": {
  "u_Radius": "Smoothing.Radius",
  "u_Enabled": "Settings.Enabled",
  "u_Axis": 0,
  "u_Scale": 1.0,
  "u_Color": [1.0, 0.5, 0.0]
}
```

The number format decides the type: write `1` for an `int` uniform and `1.0` for a
`float` one. Lists of two to four numbers become vectors.

Parameter bindings use the stored `CustomInspector` value type. Integers,
floats, booleans, and vectors are uploaded directly. Texture parameters bind
the texture and can optionally set a presence uniform:

```json
"u_Heightmap": {
  "Parameter": "Source.Heightmap",
  "PresenceUniform": "u_HasHeightmap"
}
```

Curve parameters upload the control-point array and a point-count uniform. Use
`PointCountUniform` when the shader uses a name other than the default
`<uniform>PointCount`:

```json
"u_Curve": {
  "Parameter": "Curve.Curve",
  "PointCountUniform": "u_CurvePointCount"
}
```

The supported inspector parameter types and widgets are documented above in
the generic schema. The parameter must exist in `Inspector.Sections`. A misspelled
*uniform* name is not detected and leaves the shader's default value.

### Adding a new filter

1. Create a shader directory under
   `Data/shaders/generation/filters/<category>/<id>/`.
2. Add one or more compute shaders. Include `field_common.glsl`, use the
   standard bindings, and write the operation result to `OutputData`.
3. Create a definition under
   `Data/inspectors/Filters/<Category>/<Name>.json` using the `Runtime` and
   `Inspector` schema above.
4. Add the definition to `Data/inspectors/Filters/Inspector.json` with a
   relative `$include` entry.
5. Add inspector parameters under `Inspector.Sections` and bind them from
   `Uniforms` using paths such as `Settings.Radius`.
6. Build and start the application. The startup log should report the updated
   filter-definition count; then exercise the filter with strength zero, full
   strength, a mask, and another filter before and after it in the stack.

Here is a small complete definition for a value-inverting operation. It needs
one shader at `generation/filters/shaping/invert/invert.glsl`:

```json
{
  "ID": "invert",
  "Name": "Invert Field",
  "Category": "Shaping",
  "Description": "Moves the operation field toward its inverted value.",
  "Runtime": {
    "Steps": [
      {
        "Shader": "generation/filters/shaping/invert/invert",
        "Uniforms": { "u_Amount": "Settings.Amount" }
      }
    ]
  },
  "Inspector": {
    "ShowResetButton": true,
    "Sections": [
      {
        "Name": "Settings",
        "Label": "Settings",
        "Params": [
          {
            "Name": "Amount",
            "Type": "Float",
            "Default": 1.0,
            "Widget": "Slider",
            "Constraints": [0.0, 1.0],
            "Description": "Amount of inversion in the operation field."
          }
        ]
      }
    ]
  }
}
```

The corresponding shader is:

```glsl
#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
#include "../../common/field_common.glsl"

uniform float u_Amount;

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (coordinate.x >= u_Resolution || coordinate.y >= u_Resolution) {
        return;
    }

    float inputValue = sampleInput(coordinate);
    writeOutput(coordinate, mix(inputValue, 1.0f - inputValue, u_Amount));
}
```

Finally add it to the catalog:

```json
{
  "$include": "./Shaping/Invert.json"
}
```

No filter-specific C++ is needed for this example. C++ changes are required
only when introducing a new kind of step or a new inspector value/widget type. In those cases update the
corresponding typed enum/struct or executor contract first; do not silently
invent another JSON convention.

### Filter validation checklist

- The definition is included by `Filters/Inspector.json`.
- `ID` is unique and stable.
- Every `Shader` path resolves to a `.glsl` file.
- Every uniform name matches the shader.
- Every shader writes all in-bounds pixels of the fields in `Writes`.
- The filter behaves correctly at zero strength, full strength, and with a mask.
- Shader validation uses TerraForge's include preprocessing and field-format
  define; running a raw GLSL validator directly on custom `#include` files is
  not equivalent to the runtime shader path.
