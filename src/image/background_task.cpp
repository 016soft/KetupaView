#include "background_task.h"

#include <QCoreApplication>

#include <new>
#include <stdexcept>

namespace ketupaview::ui {

QString backgroundTaskFailureMessage(std::exception_ptr error)
{
    try {
        if (error) {
            std::rethrow_exception(error);
        }
    } catch (const std::bad_alloc &) {
        return QCoreApplication::translate("ImageLoading",
                                           "Not enough memory to load this item");
    } catch (const std::exception &exception) {
        return QCoreApplication::translate("ImageLoading", "Background task failed: %1")
            .arg(QString::fromLocal8Bit(exception.what()));
    } catch (...) {
    }
    return QCoreApplication::translate("ImageLoading", "Background task failed");
}

} // namespace ketupaview::ui
