# root-plugins

PhotoPeakFit fits peaks in 1D ROOT histograms. MatrixGate gates and projects 2D ROOT histograms.

## Build and install

You need CERN ROOT with native GUI support, CMake, and a C++17 compiler. With `root-config` on your `PATH`, run these commands from the repository root.

```bash
make
cmake --install build --prefix "$HOME/.local"
```

In a desktop ROOT session, use the following macro from the repository root to load all plugins built together.

```cpp
.x build/Load.C
```

For an installed build, use `.x ~/.local/Load.C`. The same template generates the individual `LoadPhotoPeakFit.C` and `LoadMatrixGate.C` macros.

You can build either plugin on its own from the repository root.

```bash
cmake -S MatrixGate -B build-matrix
cmake --build build-matrix
cmake -S PhotoPeakFit -B build-photo
cmake --build build-photo
```

Load the corresponding macro from its build directory. MatrixGate can project and extract spectra on its own. Its **PhotoPeakFit (f)** action loads the optional fitter when available. For that action, build both plugins together or load PhotoPeakFit explicitly.

## Start PhotoPeakFit in ROOT

At the ROOT prompt, open your file, draw a 1D histogram, and start PhotoPeakFit. Replace the example file and object names with your own.

```cpp
auto* file = TFile::Open("data.root");
auto* hist = file->Get<TH1>("spectrum");
hist->Draw();
PhotoPeakFit::Start();
```

`Start()` uses the current ROOT pad (`gPad`). On a canvas divided with `c->Divide(3,2)`, use `c->cd(6)` before `Start()` to start on the spectrum drawn in pad 6. To specify the target explicitly, use `PhotoPeakFit::Start(hist, pad)`.

Start once, then click the spectrum in any ordinary native canvas or subpad, including canvases opened later. The first click selects the target. The same editor follows it and restores that spectrum's peak selections and fit range. Use `PhotoPeakFit::StopAll()` to end the mode across canvases.

In **Pick peaks** mode, click an existing peak marker on the spectrum to select it, then press lowercase `d` to delete only that peak. The `Delete` key does the same thing.

For a multi-peak fit, enabling **Relative FWHM** initializes each reference width using `sqrt(F² + G²(centroid/1000) + H²(centroid/1000)²)` in histogram-axis units. The **Peaks** tab starts with the RadWare defaults `F = 3`, `G = 2`, and `H = 0` each time the mode becomes active.

As you edit **F**, **G**, or **H**, the selected peak’s **FWHM** previews the new width immediately. Press Enter or leave the field to update all peaks at their current centroids. Use **Recalculate peak widths** to reapply the same coefficients after moving peaks.

**WSCALE** multiplies all reference widths during fitting. It starts at `1` with default bounds of `0.1` to `10`. A value of `0.8` makes every peak 20% narrower. Choose **Limited** on the **Shape** tab to set custom positive bounds.

Click the spectrum and press `F9` to show ROOT’s crosshair across the entire canvas, including all pads on a divided canvas. Press `F9` again to hide it. This works in both **Browse** and **Pick peaks** modes.

The fit report opens with **PhotoPeakFit result for "histogram title" (histogram name)**. The heading appears in bold green in **Results** and in the terminal. The **Peaks** section lists peaks by fitted centroid from lowest to highest. Each peak keeps its editor ID, so the printed peak numbers can appear out of sequence.

## Start MatrixGate in ROOT

At the ROOT prompt, open your file and pass a `TH2` to MatrixGate. Keep the file open while using the matrix.

```cpp
auto* file = TFile::Open("data.root");
auto* matrix = file->Get<TH2>("matrix");
MatrixGate::Start(matrix);
```

Gate lines snap to the original matrix bin edges, even when the display is rebinned. Drag a boundary or use the slider to select the nearest edges. Typed limits include every bin intersecting the half-open interval `[Low, High)`. With unit bins starting at zero, edges 1 and 6 select exactly five bins (ROOT bins 2 through 6).

Drag a signal or background boundary on the total projection or move its slider. The right plot updates as the selected bins change. MatrixGate combines rapid mouse events and recomputes from the full matrix on release. Press Enter or leave a numeric field to apply edits. Use **Refresh** or `MatrixGate::Update(matrix)` to reread a matrix modified in ROOT.

The right-hand **Gated result** plot shows the scaled background as a red dashed curve labeled **Subtracted background**. The dashed signal and background gate boundaries span the total projection on both linear and logarithmic Y scales.

Click the total projection or **Gated result** plot and press `F9` to show or hide its crosshair. Each plot has its own setting in both **Browse** and **Pick range** modes.

MatrixGate handles clicks and shortcuts on its two embedded plots. Its **PhotoPeakFit (f)** button opens the selected spectrum on a separate canvas in the shared PhotoPeakFit editor. Click that snapshot or any other open spectrum to switch between them.

## Extract a histogram in ROOT

Click **Extract histogram (x)** beside **Fit layer**, or give the source plot keyboard focus and press lowercase `x`. Each press draws an independent copy on a new ROOT canvas and keeps earlier extractions available. The copy preserves the histogram title, current binning, bin contents and errors.

| Source plot | Histogram extracted |
| --- | --- |
| PhotoPeakFit spectrum | The histogram selected in **Fit layer** on the active pad |
| MatrixGate total projection (left) | The total projection |
| MatrixGate **Gated result** (right) | The **Raw**, **Scaled BG** or **Net** spectrum selected in **Fit layer**, even when that layer is hidden |

Extraction copies the displayed result, including the last valid result if an edit failed.

Both plugins take the first available name in the sequence `extracted_hist`, `extracted_hist1`, `extracted_hist2`, and so on. The window title shows the assigned histogram name. Canvases follow the same rule with `extracted_canvas`. Generated object names use ASCII letters, digits, and underscores.

For example, in a fresh ROOT session, extract RG6 in PhotoPeakFit and then Net in MatrixGate. You can access both spectra at the ROOT prompt.

```cpp
extracted_hist->GetTitle()         // RG6
extracted_hist1->Integral()       // Net
ghist == extracted_hist1          // ghist tracks the latest extraction
extracted_hist->SetName("rg6")
rg6->Integral()
extracted_canvas->cd()            // Return to the RG6 canvas
```

The next extraction can now use `extracted_hist` again. The renamed `rg6` and the Net spectrum remain available by name. Each open canvas can be selected independently. Closing a canvas keeps its histogram in memory. To release a copy you have finished with, use its name, for example `delete extracted_hist1;`. Use `rg6->Write("rg6")` with a writable ROOT file selected to keep RG6 across sessions.

Both `PhotoPeakFit::ExtractedHistogram()` and `MatrixGate::ExtractedHistogram()` still return their plugin's latest copy. Rebinning or fitting a copy preserves the source. The snapshot includes histogram data and omits attached fits and canvas overlays.

## Shortcuts

Click the target plot to give it keyboard focus. In PhotoPeakFit, select the pad containing the spectrum you want to work with. MatrixGate view shortcuts work on both the total projection and the result plot.

| Input | PhotoPeakFit | MatrixGate |
| --- | --- | --- |
| Left click | Add a peak or select a nearby peak in **Pick peaks** mode | Click two edges to set a gate on the total projection in **Pick range** mode |
| Shift + left click | Click twice to set the fit-range bounds in **Pick peaks** mode | |
| [`x` (extract histogram)](#extract-a-histogram-in-root) | Open the selected **Fit layer** histogram on a new canvas | Open the total projection (left) or selected **Fit layer** (right) on a new canvas |
| `f` | Run the fit | Open PhotoPeakFit for the focused plot |
| `Enter` | Run the fit | Apply gate edits on the total projection in **Pick range** mode |
| `d` | Delete the selected peak | |
| `Delete` | Delete the selected peak | Delete the selected gate on the total projection in **Pick range** mode |
| `Esc` | Switch to **Browse** mode | Switch to **Browse** mode from the total projection |
| `n` | Clear the fit, peak selections, and fit range | |
| `b` | Recalculate the TSpectrum background | |
| `w` / `q` | Rebin / undo rebinning | Rebin / undo rebinning |
| `l` | Toggle linear/logarithmic Y on the active pad in either interaction mode | Toggle linear/logarithmic Y on the focused projection or result plot in either interaction mode |
| `F9` | Toggle the crosshair across the active canvas | Toggle the crosshair on the focused projection or result canvas |
| `←` / `→` | Pan the view | Pan the focused plot |
| `o` | Unzoom the axes | Unzoom the focused plot |
| `Shift+E` | Open ROOT’s X-axis range dialog and apply the range across the canvas | Open ROOT’s X-axis range dialog for the focused plot |
| `Ctrl+C` / `Cmd+C` | Copy selected text in **Results** | |
| `Ctrl+A` / `Cmd+A` | Select all text in **Results** | |
