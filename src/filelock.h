#pragma once

#include <QString>

class FileLock
{
public:
    enum class Mode { Wait, Try };
    enum class Status { Locked, Busy, Error };

    explicit FileLock(const QString &path, Mode mode = Mode::Wait);
    ~FileLock();
    Q_DISABLE_COPY_MOVE(FileLock)

    Status status() const { return state; }

private:
    Status state = Status::Error;
    int descriptor = -1;
};
