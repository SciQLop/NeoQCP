import gc
def pytest_unconfigure(config):
    from PySide6.QtCore import QCoreApplication, QEvent
    for _ in range(3):
        gc.collect()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
