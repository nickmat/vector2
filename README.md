# Vector2

Vector2 is an early C++17/wxWidgets vector drawing application inspired by Vector for the Psion. It supports step-by-step line, polyline, circle, arc and text drawing on an A4 page (1:1, millimetres). It saves and opens its own SVG subset; arbitrary SVG files are not yet supported.

The application icon is derived from `vector.gif`: `assets/vector.ico` provides Windows executable and window icons, and `assets/vector.xpm` provides the window icon on other platforms. Both are embedded at build time.

## Using the application

- View and drawing modes are in the left column of the tool palette; editing modes are in the right column. The top toolbar holds file, undo/redo, snap and zoom actions. Hover over an icon for its name.
- Select **Line** (L), click to set its start point, move the mouse to preview, and click to set its end.
- Select **Polyline** (P), click to set the start and subsequent points, and double-click to set the final point and finish. A polyline needs at least two distinct consecutive points; double-clicking the last point already placed also finishes it. Press Escape to cancel the entire unfinished element. Unfinished elements are previews and are not saved.
- Select **Polygon** (Shift+P) and draw it like a polyline. Its last point is automatically connected to the first, with the closing edge shown in the preview. Like a polyline, it needs at least two points; it is unfilled, can be selected and moved as one element, and is saved as an SVG polygon.
- Select **Box** (B), click one corner, then click the opposite corner. The preview follows the drawing point; Escape cancels. Both width and height must be nonzero. The completed box is an ordinary four-vertex polygon.
- Select **Circle** (C), click its centre, then click a point on its circumference to set the radius. The circle is previewed between clicks; a zero radius is rejected and Escape cancels.
- Select **Quadrant** (Q), click the centre, then the start point to set the radius and angle. A 90-degree arc runs clockwise from that point, and the preview follows the drawing point. Escape cancels. The completed element is an ordinary centre arc.
- Select **Arc (centre)**, then click the centre, start point (setting radius and start angle), and end direction. The arc runs clockwise from start to end; the third point sets direction, not radius. Select **Arc (3 point)** to click the beginning, end, then a point on the desired arc. A preview appears as you move the pointer. Collinear three-point arcs are drawn as straight segments through their three points and retain their arc type; nearly straight arcs may also appear straight at the current zoom. Coincident points are rejected; Escape cancels.
- Select **Text** (T), click the start of the baseline, type a single line and press Enter to finish. Backspace deletes the last character and Escape cancels. Set the font, size, bold and italic with **Draw > Text font** before placing text. Single-letter drawing shortcuts are suspended while typing. Text is selectable by its bounding box and can be moved and grouped. Text is saved as SVG text; a different system may substitute a missing font.
- Select **Move** (M, on the palette or the Edit menu). Click element outlines to add them to the selection, then double-click to finish selecting. Double-clicking also abandons an unfinished selection box; if nothing is selected, selection starts again. Alternatively, drag a selection box or click its two opposite corners to add objects and finish selecting. Then click the *from* and *to* points to complete the move. For lines, polylines and polygons, a box formed to the right is a **window** and selects only objects with all points inside it; a box formed to the left is a **crossing** box and selects each object with at least one point inside it. Circle selection is described below. Each selected object, including a group, moves as a whole. Selected objects are shown with thin grey lines; after choosing the from point, a dashed preview follows the mouse. Only visible layers can be newly selected; objects already selected stay selected if their layer is hidden. A move is one undo step; Esc cancels.
- **Copy** (Shift+C, on the palette or Edit menu) uses the same selection, from-point and to-point steps as Move, but leaves the originals in place. Copies are added on top of their originals' respective layers, in selection order; hidden-after-selection objects are copied too, with a notice. Each copy is one undo step; Escape cancels. Choosing the same from and to point creates overlapping duplicates. Touch or box selection currently selects both coincident objects, so Undo is the way to remove an accidental duplicate immediately.
- **Rotate** (R, on the palette or Edit menu) uses the normal selection process. Choose the rotation point, then choose the angle using the guide line and rotated preview: east is zero, down is 90 degrees clockwise. A zero rotation makes no edit; Escape cancels. Selected objects, including grouped text, rotate together in one undoable edit. Objects hidden after selection are still rotated, with a notice.
- **Scale** (S, on the palette or Edit menu) uses the normal selection process, then asks for a centre, a base point, and a scale point. The ratio of their distances from the centre sets a uniform scale; the direction of the scale point does not rotate the objects. A guide and scaled preview follow the drawing point. The base and scale distances must be nonzero; a factor of one makes no edit. Selected objects stay on their layers, including objects hidden after selection (with a notice). Scaling is one undo step; Escape cancels.
- **Stretch** (Shift+S, on the palette or Edit menu) selects individual defining points rather than whole objects. Click near points and double-click to finish, or use a box; both box directions select the points inside it. Blue squares mark selected points. Choose a from point and a to point, with a deformation preview between them. Points in groups can be stretched without ungrouping; circles move by their centres and text by its baseline anchor. Arc defining points can be stretched individually, but invalid resulting geometry is rejected. Hidden-after-selection points are still moved, with a notice. Stretch is one undo step; Escape cancels.
- **Break** (Shift+B, on the palette or Edit menu) selects lines, polylines, polygons, circles and arcs using the normal selection process, then asks for two distinct points defining the cutting line. The line extends infinitely in both directions beyond the guide. Lines and polylines are split; polygons become open polylines, circles become centre arcs, and arcs retain their construction type. Groups and text cannot be selected for Break: ungroup first. Break affects selected elements only, including those hidden after selection (with a notice), and is one undo step. Escape cancels.
- **Mirror** (Shift+M, on the palette or Edit menu) uses the normal selection process, then asks for two distinct points on the mirror line. A guide and reflected preview follow the drawing point. It creates reflected copies, including mirrored text, leaving originals on their layers. Objects hidden after selection are copied too, with a notice. The operation is one undo step; Escape cancels.
- The blue diagonal cross marks the current drawing point in drawing and Move modes; it can be separated from the mouse pointer by snapping. The red cross marks the last confirmed point and stays in drawing coordinates as the view changes. Drawing outside the page is allowed, but SVG viewers may clip it at the page edge.
- Grid and endpoint snapping are enabled by default; use **Snap** to toggle both. Grid spacing is 5 mm. Nearby line endpoints, polyline vertices (including points of the current polyline), circle centres and defining arc points take priority.
- **View > Show grid** displays dots along every fifth row and column; those rows and columns show every grid point. Dot size follows their on-screen spacing, within DPI-aware limits. Grid visibility is independent of snapping and extends outside the page. At low zoom, points are thinned to avoid crowding; snap spacing remains 5 mm. The grid is a view aid and is not saved in SVG drawings.
- Use **View** (V) to navigate without drawing; the application starts in this mode and left-drag pans. Select a drawing tool to draw again. Switching modes cancels an unfinished element.
- **Group** (G) and **Ungroup** (Shift+G) are on the palette and Edit menu. Click objects and double-click an object or empty space to finish selection, or use a box; then click once more to create the group or release the selected groups one level. Selected objects remain highlighted until confirmation; Escape cancels. Direct selection reaches at least six DIP from the stroke's centre, or its visible edge when wider, independently of snapping, and selects all visible objects within reach (including whole groups). A click on blank space starts a two-click selection box; dragging always makes a box, even when starting on an object. Grouping requires at least two objects and moves them to the top of the visible active layer, retaining their relative drawing order. Ungrouping leaves children on their group's layer. Both operations are undoable. Groups can nest (up to 64 levels) and are stored as SVG `<g>` elements. A crossing selection that touches a group selects the entire group. Stretch can move individual defining points within groups; Properties can inspect or edit individual members without ungrouping.
- **Delete** (D, on the palette or Edit menu) uses the same selection process as Group. Select objects by touch or box, then click once more to delete them; Escape cancels before confirmation. Groups are deleted as whole objects. Selected objects remain selected if their layer is subsequently hidden, and will still be deleted; a notice identifies when deletion affected a hidden layer. Deletion is one undo step, restoring objects to their original layers and order.
- **Properties** (Ctrl+I, on the palette or Edit menu) uses the normal selection and a confirmation click. A single element opens its properties; multiple elements or a group open a list. Open an item or double-click it to inspect and edit it, including nested groups. Coordinates and text size use drawing units; text angle is in clockwise degrees. Text content, family, size and style changes are remeasured using the current system font. Use OK at each list level to keep changes, or Cancel to discard changes made within that list. All accepted changes form one undo step; unchanged or cancelled dialogs make no edit. Elements hidden after selection can still be edited, with a notice.
- For circles and arcs, a rightward selection box must contain the entire curve; a leftward box selects it when it touches the curve, not merely the interior of its circle. These rules also apply inside groups. Direct selection touches the curve.
- **Layers** are listed in the panel on the right (top layer first). The highlighted layer is the one you draw on; tick a layer to show it. Layers can be added, renamed, deleted and reordered (Up/Down), and **Show all** makes every layer visible. Hidden layers are not drawn or snapped to.
- Layer visibility and the active layer are view settings: you can change them between steps of an unfinished element, they are not undoable and do not mark the drawing as modified. An unfinished element stays on the layer where it started; if that layer is hidden, the element cannot be completed (or a new one started) until it is shown. Adding, deleting, renaming and reordering layers are undoable and cancel any unfinished element. Undo or redo of an element on a hidden layer is still applied and a message says so.
- In SVG each layer is a top-level `<g v2:layer="name">` (with `display="none"` when hidden), in drawing order with the last on top. At least one layer is required and names must be unique. Arcs are standard SVG paths with Vector2 metadata preserving their construction type and defining points. External editors can display them, but changing a path or stripping its metadata prevents Vector2 from reopening that arc.
- Use the mouse wheel to scroll vertically, Shift+wheel to scroll horizontally, and Ctrl+wheel or the toolbar to zoom. You can also use the scrollbars, or middle-drag to pan in any mode. **Fit page** returns to the page. Zoom does not alter drawing geometry.
- Use New, Open, Save and Save As for SVG files, and Undo/Redo for completed elements. Each polyline is one undo step. The application asks before discarding unsaved changes.

SVG files with content outside the supported subset are rejected rather than silently discarded. Page settings, additional drawing tools, shapes, symbols and connectors are planned for later milestones.

## Build on Windows with Visual Studio and vcpkg

Install Visual Studio 2022 or newer with the **Desktop development with C++** workload, CMake 3.21 or newer, Git, and [vcpkg](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started?pivots=shell-powershell). Bootstrap vcpkg as described in its installation guide. From PowerShell, set `VCPKG_ROOT` to the root of your vcpkg checkout, then run:

```powershell
$env:VCPKG_ROOT = 'C:\path\to\vcpkg'
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
.\build\Release\vector2.exe
```

The vcpkg manifest installs wxWidgets and its dependencies on the first configure. It pins the dependency registry baseline for repeatable builds; this initial build may take some time. Use a vcpkg checkout with access to the pinned baseline. Alternatively, configure the CMake project in Visual Studio with the vcpkg toolchain file set in your local CMake configuration.

## Build on Ubuntu

```sh
sudo apt-get update
sudo apt-get install -y cmake g++ libwxgtk3.2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/vector2
```

The app needs a graphical desktop session to run. Other platforms can use an installed wxWidgets package or vcpkg with an appropriate compiler and toolchain.

## Tests

Run `ctest --test-dir build -C Release --output-on-failure` after building. For single-configuration generators, omit `-C Release`.

## GitHub

The included GitHub Actions workflow builds on Windows and Ubuntu for pushes, pull requests, and manual runs.
To publish this folder, create an empty GitHub repository, then initialize Git locally,
commit the files, add the repository as `origin`, and push your branch.
Do not commit the generated `build`, `.vs`, or `vcpkg_installed` directories.
