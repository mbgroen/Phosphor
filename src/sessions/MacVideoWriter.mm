#include "MacVideoWriter.h"

#include <QFile>
#include <QMetaObject>
#include <QPointer>

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <cstring>

// Built with ARC (see CMakeLists.txt): the Objective-C objects below are
// released when Private goes.
struct MacVideoWriter::Private {
    AVAssetWriter *writer = nil;
    AVAssetWriterInput *input = nil;
    AVAssetWriterInputPixelBufferAdaptor *adaptor = nil;
    QSize size;
    qint64 lastTime = -1;
    int frames = 0;
    bool finishing = false;
    QString error;

    QString writerError() const
    {
        NSError *e = writer.error;
        return e ? QString::fromNSString(e.localizedDescription)
                 : QStringLiteral("The video couldn't be written.");
    }
};

MacVideoWriter::MacVideoWriter()
    : d(new Private)
{
}

MacVideoWriter::~MacVideoWriter()
{
    if (d->writer && !d->finishing) finishAndWait(nullptr);
    delete d;
}

bool MacVideoWriter::open(const QString &path, QSize size, int fps, QString *error)
{
    @autoreleasepool {
        QFile::remove(path); // AVAssetWriter won't write over a file
        NSError *e = nil;
        d->writer = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:path.toNSString()]
                                             fileType:AVFileTypeMPEG4
                                                error:&e];
        if (!d->writer) {
            if (error) *error = e ? QString::fromNSString(e.localizedDescription)
                                  : QStringLiteral("The video file couldn't be made.");
            return false;
        }
        NSDictionary *settings = @{
            AVVideoCodecKey: AVVideoCodecTypeH264,
            AVVideoWidthKey: @(size.width()),
            AVVideoHeightKey: @(size.height()),
            AVVideoCompressionPropertiesKey: @{
                AVVideoExpectedSourceFrameRateKey: @(fps),
                AVVideoMaxKeyFrameIntervalKey: @(fps * 2),
                AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
            },
        };
        d->input = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:settings];
        d->input.expectsMediaDataInRealTime = YES;
        // QImage::Format_RGB32 is B, G, R, 0xff in memory: 32BGRA.
        NSDictionary *bufferAttributes = @{
            (id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
            (id)kCVPixelBufferWidthKey: @(size.width()),
            (id)kCVPixelBufferHeightKey: @(size.height()),
        };
        d->adaptor = [AVAssetWriterInputPixelBufferAdaptor
            assetWriterInputPixelBufferAdaptorWithAssetWriterInput:d->input
                                       sourcePixelBufferAttributes:bufferAttributes];
        if (![d->writer canAddInput:d->input]) {
            if (error) *error = QStringLiteral("This Mac can't write H.264 video of this size.");
            d->writer = nil;
            return false;
        }
        [d->writer addInput:d->input];
        if (![d->writer startWriting]) {
            if (error) *error = d->writerError();
            d->writer = nil;
            return false;
        }
        [d->writer startSessionAtSourceTime:kCMTimeZero];
        d->size = size;
        return true;
    }
}

bool MacVideoWriter::write(const QImage &picture, qint64 microseconds)
{
    if (!d->writer || d->finishing) return false;
    if (d->writer.status == AVAssetWriterStatusFailed) {
        d->error = d->writerError();
        return false;
    }
    if (picture.size() != d->size || picture.format() != QImage::Format_RGB32) return false;
    if (microseconds <= d->lastTime) return false; // times must only go up
    if (!d->input.readyForMoreMediaData) return false;

    @autoreleasepool {
        CVPixelBufferRef buffer = nullptr;
        CVPixelBufferPoolRef pool = d->adaptor.pixelBufferPool;
        if (!pool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &buffer) != kCVReturnSuccess)
            return false;
        CVPixelBufferLockBaseAddress(buffer, 0);
        auto *to = static_cast<uchar *>(CVPixelBufferGetBaseAddress(buffer));
        const size_t toStride = CVPixelBufferGetBytesPerRow(buffer);
        const size_t rowBytes = size_t(d->size.width()) * 4;
        for (int y = 0; y < d->size.height(); ++y)
            std::memcpy(to + y * toStride, picture.constScanLine(y), rowBytes);
        CVPixelBufferUnlockBaseAddress(buffer, 0);
        const BOOL ok = [d->adaptor appendPixelBuffer:buffer withPresentationTime:CMTimeMake(microseconds, 1000000)];
        CVPixelBufferRelease(buffer);
        if (!ok) {
            d->error = d->writerError();
            return false;
        }
    }
    d->lastTime = microseconds;
    ++d->frames;
    return true;
}

QString MacVideoWriter::error() const
{
    return d->error;
}

int MacVideoWriter::framesWritten() const
{
    return d->frames;
}

void MacVideoWriter::finish(QObject *context, std::function<void(bool, const QString &)> done)
{
    if (!d->writer || d->finishing) {
        if (done) done(false, d->error.isEmpty() ? QStringLiteral("Nothing was recorded.") : d->error);
        return;
    }
    d->finishing = true;
    if (d->writer.status != AVAssetWriterStatusWriting || d->frames == 0) {
        d->error = d->frames == 0 ? QStringLiteral("Nothing was recorded.") : d->writerError();
        [d->writer cancelWriting];
        if (done) done(false, d->error);
        return;
    }
    [d->input markAsFinished];
    QPointer<QObject> guard(context);
    AVAssetWriter *writer = d->writer; // kept alive by the block
    [writer finishWritingWithCompletionHandler:^{
        const bool ok = writer.status == AVAssetWriterStatusCompleted;
        const QString error = ok ? QString()
                                 : (writer.error ? QString::fromNSString(writer.error.localizedDescription)
                                                 : QStringLiteral("The video couldn't be finished."));
        // Back on the thread the recording belongs to.
        if (guard && done)
            QMetaObject::invokeMethod(guard.data(), [guard, done, ok, error] {
                if (guard) done(ok, error);
            }, Qt::QueuedConnection);
    }];
}

bool MacVideoWriter::finishAndWait(QString *error)
{
    if (!d->writer || d->finishing) return false;
    d->finishing = true;
    if (d->writer.status != AVAssetWriterStatusWriting) {
        [d->writer cancelWriting];
        if (error) *error = d->writerError();
        return false;
    }
    [d->input markAsFinished];
    dispatch_semaphore_t finished = dispatch_semaphore_create(0);
    [d->writer finishWritingWithCompletionHandler:^{
        dispatch_semaphore_signal(finished);
    }];
    // A few seconds at most for a long recording; don't hang on a stuck encoder.
    dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC));
    const bool ok = d->writer.status == AVAssetWriterStatusCompleted;
    if (!ok && error) *error = d->writerError();
    return ok;
}
