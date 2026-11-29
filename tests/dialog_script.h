#pragma once

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <QList>
#include <QString>

// Диалоги, которые открывает окно, модальны: они ждут пользователя внутри
// собственного цикла событий. Этот объект отвечает им оттуда по таймеру:
// таймер продолжает работать, пока диалог ждёт.
class DialogScript : public QObject {
    Q_OBJECT

public:
    explicit DialogScript(QObject* parent = nullptr) : QObject(parent) {
        timer_.setInterval(20);
        connect(&timer_, &QTimer::timeout, this, &DialogScript::answer);
    }

    // Начинает следить за диалогами.
    void arm() { timer_.start(); }

    // Открывающийся следующим файловый диалог получает файл и принимается.
    void expectFile(const QString& path) {
        steps_.append(Step{Kind::File, path, QMessageBox::NoButton});
    }

    // Открывающийся следующим файловый диалог отменяется.
    void expectCancel() { steps_.append(Step{Kind::Cancel, QString(), QMessageBox::NoButton}); }

    // Открывающееся следующим окно сообщения получает кнопку.
    void expectMessage(QMessageBox::StandardButton button) {
        steps_.append(Step{Kind::Message, QString(), button});
    }

    // Ответлен ли каждый из ожидавшихся диалогов.
    bool isDone() const { return steps_.isEmpty(); }

    // Открылся ли диалог, которого не ждали. Такой диалог закрывается сразу,
    // чтобы тест продолжился и провалился, а не ждал вечно.
    bool sawUnexpected() const { return sawUnexpected_; }

private:
    void answer() {
        QWidget* modal = QApplication::activeModalWidget();
        if (modal == nullptr) return;
        // Вопрос самого файлового диалога, например о том, можно ли
        // заменить файл, отвечает да: он является частью выбора файла.
        auto* box = qobject_cast<QMessageBox*>(modal);
        if (box != nullptr && qobject_cast<QFileDialog*>(box->parentWidget()) != nullptr &&
            box->button(QMessageBox::Yes) != nullptr) {
            box->button(QMessageBox::Yes)->click();
            return;
        }
        if (steps_.isEmpty()) {
            sawUnexpected_ = true;
            if (auto* dialog = qobject_cast<QDialog*>(modal)) {
                static_cast<QDialog*>(dialog)->reject();
            } else {
                modal->close();
            }
            return;
        }
        const Step step = steps_.takeFirst();
        if (step.kind == Kind::Message) {
            QAbstractButton* button = box != nullptr ? box->button(step.button) : nullptr;
            if (button != nullptr) {
                button->click();
            } else if (box != nullptr) {
                box->reject();
            }
            return;
        }
        auto* dialog = qobject_cast<QFileDialog*>(modal);
        if (dialog == nullptr) {
            modal->close();
        } else if (step.kind == Kind::File) {
            // Путь вписывается в поле имени, как вписал бы его
            // пользователь. Вписывается весь путь, чтобы каталог диалога
            // не имел значения.
            dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))->setText(step.path);
            static_cast<QDialog*>(dialog)->accept();
        } else {
            static_cast<QDialog*>(dialog)->reject();
        }
    }

    enum class Kind { File, Cancel, Message };
    struct Step {
        Kind kind;
        QString path;
        QMessageBox::StandardButton button;
    };

    QTimer timer_;
    QList<Step> steps_;
    bool sawUnexpected_ = false;
};

// Собирает адреса, которые программа просит систему открыть.
class UrlReceiver : public QObject {
    Q_OBJECT

public:
    QList<QUrl> opened;

public slots:
    void openUrl(const QUrl& url) { opened << url; }
};
