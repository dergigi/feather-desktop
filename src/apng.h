#pragma once

#include <QImage>
#include <memory>

class QIODevice;

// The owner keeps the compressed image alive for the lifetime of the decoder.
class Apng {
    struct Decoder;
    std::unique_ptr<Decoder> decoder;
public:
    Apng();
    ~Apng();
    static bool animated(QIODevice &file);
    bool open(QIODevice &file, QSize size, int &frames, int &repeats);
    QImage next(int &delay);
};
