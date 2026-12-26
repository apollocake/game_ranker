#pragma once

#include <QPixmap>
#include <QWidget>

class ImageCache;

/// A picture that only starts loading once it's on screen.
class PictureBox : public QWidget
{
    Q_OBJECT
public:
    PictureBox(QSize size, ImageCache *images, QWidget *parent = nullptr);
    /// `title` shows until the picture is there.
    void setPicture(const QString &url, const QString &title = {}, bool isGroup = false);
    QPixmap pixmap() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ImageCache *m_images;
    QString m_url;
    QString m_title;
    bool m_isGroup = false;
};
