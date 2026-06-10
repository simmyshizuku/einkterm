#include "HalDisplay.h"

#include <algorithm>

HalDisplay display;

HalDisplay::HalDisplay() { clearScreen(); }

void HalDisplay::begin(bool seamless) { clearScreen(); }

void HalDisplay::setRepaintCallback(RepaintCallback callback) { repaintCallback_ = std::move(callback); }

void HalDisplay::clearScreen(uint8_t color) const { std::memset(frameBuffer_, color, BUFFER_SIZE); }

void HalDisplay::drawImage(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                           bool fromProgmem) const {
  (void)imageData;
  (void)x;
  (void)y;
  (void)w;
  (void)h;
}

void HalDisplay::drawImageTransparent(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                                      bool fromProgmem) const {
  (void)imageData;
  (void)x;
  (void)y;
  (void)w;
  (void)h;
}

void HalDisplay::displayBuffer(RefreshMode mode, bool turnOffScreen) {
  (void)turnOffScreen;
  if (repaintCallback_) repaintCallback_(mode, 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void HalDisplay::refreshDisplay(RefreshMode mode, bool turnOffScreen) { displayBuffer(mode, turnOffScreen); }

void HalDisplay::displayWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool turnOffScreen) {
  (void)turnOffScreen;
  const uint16_t x0 = std::min<uint16_t>(x, DISPLAY_WIDTH);
  const uint16_t y0 = std::min<uint16_t>(y, DISPLAY_HEIGHT);
  const uint16_t x1 = std::min<uint16_t>(static_cast<uint16_t>(x0 + w), DISPLAY_WIDTH);
  const uint16_t y1 = std::min<uint16_t>(static_cast<uint16_t>(y0 + h), DISPLAY_HEIGHT);
  if (repaintCallback_) repaintCallback_(FAST_REFRESH, x0, y0, static_cast<uint16_t>(x1 - x0), static_cast<uint16_t>(y1 - y0));
}

void HalDisplay::deepSleep() {}

uint8_t* HalDisplay::getFrameBuffer() const { return const_cast<uint8_t*>(frameBuffer_); }

void HalDisplay::copyGrayscaleBuffers(const uint8_t* lsbBuffer, const uint8_t* msbBuffer) {
  (void)lsbBuffer;
  (void)msbBuffer;
}

void HalDisplay::copyGrayscaleLsbBuffers(const uint8_t* lsbBuffer) { (void)lsbBuffer; }

void HalDisplay::copyGrayscaleMsbBuffers(const uint8_t* msbBuffer) { (void)msbBuffer; }

void HalDisplay::cleanupGrayscaleBuffers(const uint8_t* bwBuffer) { (void)bwBuffer; }

void HalDisplay::displayGrayBuffer(bool turnOffScreen) { (void)turnOffScreen; }

void HalDisplay::writeGrayscalePlaneStrip(bool lsbPlane, const uint8_t* rows, uint16_t yStart, uint16_t numRows) {
  (void)lsbPlane;
  (void)rows;
  (void)yStart;
  (void)numRows;
}

bool HalDisplay::supportsStripGrayscale() const { return false; }

uint16_t HalDisplay::getDisplayWidth() const { return DISPLAY_WIDTH; }

uint16_t HalDisplay::getDisplayHeight() const { return DISPLAY_HEIGHT; }

uint16_t HalDisplay::getDisplayWidthBytes() const { return DISPLAY_WIDTH_BYTES; }

uint32_t HalDisplay::getBufferSize() const { return BUFFER_SIZE; }
