#pragma once

#include <stddef.h>
#include <stdint.h>

enum class FirmwareUploadError {
  None, Busy, InvalidField, MultipleFiles, StartFailed, WriteFailed,
  EmptyFile, Incomplete, FinishFailed, Aborted
};

template <typename Writer>
class FirmwareUpload {
 public:
  explicit FirmwareUpload(Writer& writer) : writer_(writer) {}

  void start(bool available, bool correctField) {
    if (state_ != State::Ready) {
      fail(FirmwareUploadError::MultipleFiles);
    } else if (!available) {
      fail(FirmwareUploadError::Busy);
    } else if (!correctField) {
      fail(FirmwareUploadError::InvalidField);
    } else if (!writer_.begin()) {
      fail(FirmwareUploadError::StartFailed);
    } else {
      state_ = State::Receiving;
    }
  }

  void write(uint8_t* data, size_t size) {
    if (state_ != State::Receiving || size == 0) return;
    if (writer_.write(data, size) != size) {
      fail(FirmwareUploadError::WriteFailed);
    } else {
      bytes_ += size;
    }
  }

  void fileEnd(size_t total) {
    if (state_ != State::Receiving) return;
    if (bytes_ == 0) fail(FirmwareUploadError::EmptyFile);
    else if (bytes_ != total) fail(FirmwareUploadError::Incomplete);
    else state_ = State::Received;
  }

  bool finish() {
    if (state_ == State::Ready || state_ == State::Receiving) {
      fail(FirmwareUploadError::Incomplete);
    }
    if (state_ != State::Received) return false;
    if (!writer_.finish()) {
      fail(FirmwareUploadError::FinishFailed);
      return false;
    }
    state_ = State::Finished;
    return true;
  }

  void abort() { fail(FirmwareUploadError::Aborted); }
  FirmwareUploadError error() const { return error_; }

  void reset() {
    if (state_ == State::Receiving || state_ == State::Received) writer_.abort();
    state_ = State::Ready;
    error_ = FirmwareUploadError::None;
    bytes_ = 0;
  }

 private:
  enum class State { Ready, Receiving, Received, Failed, Finished };

  void fail(FirmwareUploadError error) {
    if (state_ == State::Receiving || state_ == State::Received) writer_.abort();
    state_ = State::Failed;
    error_ = error;
  }

  Writer& writer_;
  State state_ = State::Ready;
  FirmwareUploadError error_ = FirmwareUploadError::None;
  size_t bytes_ = 0;
};
