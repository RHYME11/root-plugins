#include <RootPlugins/detail/ReportView.h>

#include <algorithm>
#include <memory>
#include <TGClient.h>
#include <TVirtualX.h>

namespace RootPluginDetail {

// ============== ReportView::ReportView ==============
// Purpose: Keep native text selection and scrolling with bounded rendering.
// Inputs: Parent and initial size. Outputs: Parent-owned results viewer.
ReportView::ReportView(const TGWindow* parent, UInt_t width,
  UInt_t height) : TGTextView(parent, width, height), fHeadingGC(fNormGC) {
  Pixel_t green;
  if(fClient->GetColorByName("#008000", green))
    fHeadingGC.SetForeground(green);
}

// ============== ReportView::~ReportView ==============
// Purpose: Release the private drawing surface.
// Inputs: Owned buffer. Outputs: Released native pixmap.
ReportView::~ReportView() {
  if(fBuffer)
    gVirtualX->DeletePixmap(fBuffer);
}

// ============== ReportView::LoadBuffer ==============
// Purpose: Load ordinary text. Inputs: Text. Outputs: Unstyled buffer.
Bool_t ReportView::LoadBuffer(const char* text) {
  return LoadBuffer(text, false);
}

// ============== ReportView::LoadBuffer ==============
// Purpose: Keep selection and scrolling when only the surrounding controls refresh.
// Inputs: Report text and heading style flag. Outputs: Replaced content only when either changes.
Bool_t ReportView::LoadBuffer(const char* text, bool highlightHeading) {
  if(!text || !*text) {
    Clear();
    return kTRUE;
  }
  if(fReport == text && fHighlightHeading == highlightHeading)
    return kTRUE;
  if(!TGTextView::LoadBuffer(text))
    return kFALSE;
  fReport = text;
  fHighlightHeading = highlightHeading;
  SetHsbPosition(0);
  SetVsbPosition(0);
  return kTRUE;
}

// ============== ReportView::Clear ==============
// Purpose: Clear the rendered report and its refresh cache together.
// Inputs: ROOT clear option. Outputs: Empty viewer.
void ReportView::Clear(Option_t* option) {
  fReport.clear();
  fHighlightHeading = false;
  TGTextView::Clear(option);
}

// ============== ReportView::DrawRegion ==============
// Purpose: Clip every text and selection draw to the visible viewport.
// Inputs: Native repaint request. Outputs: Bounded text image on the canvas.
void ReportView::DrawRegion(Int_t, Int_t, UInt_t, UInt_t) {
  const auto width = fCanvas->GetWidth();
  const auto height = fCanvas->GetHeight();
  if(!width || !height)
    return;
  if(!fBuffer || fBufferSize.fWidth != width || fBufferSize.fHeight != height) {
    if(fBuffer)
      gVirtualX->DeletePixmap(fBuffer);
    fBuffer = gVirtualX->CreatePixmap(fCanvas->GetId(), width, height);
    fBufferSize = TGDimension(width, height);
  }
  if(!fBuffer)
    return;

  // Cocoa redirects TGViewFrame text into its parent without a viewport clip.
  // A viewport-sized pixmap bounds glyphs and selection before that redirection.
  gVirtualX->FillRectangle(fBuffer, fWhiteGC(), 0, 0, width, height);
  const Long_t rowHeight = std::max(1, fMaxAscent + fMaxDescent);
  for(Long_t row = std::max(0L, fVisible.fY / rowHeight); row < fText->RowCount(); ++row) {
    const Long_t top = row * rowHeight - fVisible.fY;
    if(top >= static_cast<Long_t>(height))
      break;
    const Long_t start = ToObjXCoord(fVisible.fX, row);
    const Long_t end = std::min(fText->GetLineLength(row),
      ToObjXCoord(fVisible.fX + width, row) + 1);
    const Long_t length = end - start;
    if(length <= 0)
      continue;
    std::unique_ptr<char[]> text(fText->GetLine({start, row}, length));
    if(!text)
      continue;
    for(Long_t column = 0; column < length; ++column) {
      if(text[column] == '\t' || text[column] == 16)
        text[column] = ' ';
    }
    const Int_t left = start ? ToScrXCoord(start, row) : -fVisible.fX;
    const Int_t baseline = top + fMaxAscent;
    const bool heading = fHighlightHeading && row == 0;
    const auto normalGC = heading ? fHeadingGC() : fNormGC();
    // Preserve the base font's glyph advances for scrolling and selection hit testing.
    auto drawText = [&](GContext_t gc, Int_t x, const char* chars, Int_t count) {
      gVirtualX->DrawString(fBuffer, gc, x, baseline, chars, count);
      if(heading)
        gVirtualX->DrawString(fBuffer, gc, x + 1, baseline, chars, count);
    };
    Long_t markedStart = start;
    Long_t markedEnd = start;
    if(fIsMarked && row >= fMarkedStart.fY && row <= fMarkedEnd.fY) {
      markedStart = row == fMarkedStart.fY ? std::clamp(fMarkedStart.fX, start, end) : start;
      markedEnd = row == fMarkedEnd.fY ? std::clamp(fMarkedEnd.fX, start, end) : end;
    }
    if(markedEnd <= markedStart) {
      drawText(normalGC, left, text.get(), length);
      continue;
    }
    const Int_t prefix = markedStart - start;
    const Int_t selected = markedEnd - markedStart;
    const Int_t selectionLeft = left + gVirtualX->TextWidth(fFont, text.get(), prefix);
    const Int_t selectionWidth = gVirtualX->TextWidth(fFont, text.get() + prefix, selected);
    if(prefix)
      drawText(normalGC, left, text.get(), prefix);
    gVirtualX->FillRectangle(fBuffer, fSelbackGC(), selectionLeft, top, selectionWidth, rowHeight);
    drawText(fSelGC(), selectionLeft, text.get() + prefix, selected);
    if(prefix + selected < length)
      drawText(normalGC, selectionLeft + selectionWidth,
        text.get() + prefix + selected, length - prefix - selected);
  }
  gVirtualX->CopyArea(fBuffer, fCanvas->GetId(), fNormGC(), 0, 0, width, height, 0, 0);
}

} // namespace RootPluginDetail
