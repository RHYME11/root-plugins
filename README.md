# root-plugins

PhotoPeakFit fits peaks in 1D ROOT histograms. MatrixGate gates and projects 2D ROOT histograms.

## Build and install

You need CERN ROOT with native GUI support, CMake, and a C++17 compiler. With `root-config` on your `PATH`, run these commands from the repository root.

```bash
make
cmake --install build --prefix "$HOME/.local"
```

Run the plugins in a desktop ROOT session. To skip installation, use the loader macros in `build/`.

## Start PhotoPeakFit in ROOT

```bash
root -l "$HOME/.local/LoadPhotoPeakFit.C"
```

At the ROOT prompt, open your file, draw a 1D histogram, and start PhotoPeakFit. Replace the example file and object names with your own.

```cpp
auto* file = TFile::Open("data.root");
auto* hist = file->Get<TH1>("spectrum");
hist->Draw();
PhotoPeakFit::Start(hist, gPad);
```

In **Pick peaks** mode, click an existing peak marker on the spectrum to select it, then press lowercase `d` to delete only that peak. The `Delete` key does the same thing.

For a multi-peak fit, enabling **Relative FWHM** initializes each reference width using `sqrt(F² + G²(centroid/1000) + H²(centroid/1000)²)` in histogram-axis units. The **Peaks** tab starts with the RadWare defaults `F = 3`, `G = 2`, and `H = 0` each time the mode becomes active. Edit these values for new peaks, or click **Recalculate peak widths** to apply them to all existing peaks at their current centroids.

**WSCALE** multiplies all reference widths during fitting. It starts at `1` with default bounds of `0.1` to `10`. A value of `0.8` makes every peak 20% narrower. Choose **Limited** on the **Shape** tab to set custom positive bounds.

Click the spectrum and press `F9` to show ROOT’s crosshair across the entire canvas, including all pads on a divided canvas. Press `F9` again to hide it. This works in both **Browse** and **Pick peaks** modes.

The fit report opens with **PhotoPeakFit result for "histogram title" (histogram name)**. The heading appears in bold green in **Results** and in the terminal.

## Start MatrixGate in ROOT

```bash
root -l "$HOME/.local/LoadMatrixGate.C"
```

At the ROOT prompt, open your file and pass a `TH2` to MatrixGate. Keep the file open while using the matrix.

```cpp
auto* file = TFile::Open("data.root");
auto* matrix = file->Get<TH2>("matrix");
MatrixGate::Start(matrix);
```

The right-hand **Gated result** plot shows the scaled background as a red dashed curve labeled **Subtracted background**. The dashed signal and background gate boundaries span the total projection on both linear and logarithmic Y scales.

Click the total projection or **Gated result** plot and press `F9` to show or hide its crosshair. Each plot has its own setting in both **Browse** and **Pick range** modes.

MatrixGate opens PhotoPeakFit on a separate spectrum snapshot. The snapshot uses the same shortcuts and fit report as a standalone PhotoPeakFit session.

## Extract a histogram in ROOT

Click **Extract histogram (x)** beside **Fit layer**, or press `x` on the active plot. PhotoPeakFit copies the selected histogram with its current binning, title, bin contents and errors. MatrixGate copies the active total projection or the selected **Raw**, **Scaled BG** or **Net** layer of the shown result, including hidden layers. Pending gate edits take effect after **Update**.

The copy opens on a separate ROOT canvas. Repeat an extraction from the source to update the same preview window. Closing the preview keeps the histogram available at the prompt. Extracting while fitting a preview opens another canvas so you can continue working on the source.

At the ROOT prompt, `ghist` and `extracted_hist` both point to the latest extraction from either plugin. The initial value is `nullptr`. For example, after extracting a total projection you can inspect, rebin, or fit its copy.

```cpp
ghist
extracted_hist->Integral()
ghist->Rebin(2);
PhotoPeakFit::Start(ghist, gPad);  // With the extraction canvas selected
```

Rebinning or fitting this copy preserves the source bins and errors. MatrixGate's **PhotoPeakFit (f)** action also fits a detached copy. Each plugin retains its latest extraction through `PhotoPeakFit::ExtractedHistogram()` or `MatrixGate::ExtractedHistogram()`. An ordinary saved pointer expires when that plugin replaces its copy. To keep a result, use `ghist->Write("my_spectrum")` with a writable ROOT file selected. The snapshot contains the histogram data and omits attached fits and canvas overlays.

## Shortcuts

Click the target plot to give it keyboard focus. In PhotoPeakFit, select the pad containing the spectrum you want to work with. MatrixGate view shortcuts work on both the total projection and the result plot.

| Input | PhotoPeakFit | MatrixGate |
| --- | --- | --- |
| Left click | Add a peak or select a nearby peak in **Pick peaks** mode | Click two edges to set a gate on the total projection in **Pick range** mode |
| Shift + left click | Click twice to set the fit-range bounds in **Pick peaks** mode | |
| `x` | Extract the selected fit-layer histogram | Extract the active total projection or selected result layer |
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
