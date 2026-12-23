#pragma once

#include <QString>

/**
 * Cuts the process off from the developer's machine: temporary home and configuration, no system Git
 * configuration, no session bus, fixed identity, time zone and locale, and the offscreen platform.
 * Runs before QApplication is created; APP_TEST_MAIN does this.
 */
class TestEnvironment
{
public:
    TestEnvironment();
    ~TestEnvironment();
    Q_DISABLE_COPY_MOVE(TestEnvironment)
};

/**
 * Makes the application read its settings from disk, as a new process would, and first deletes those
 * left by another test function or data row. AppDriver calls this before each start.
 */
void prepareSettings();

/// A new empty directory, removed when the test program ends.
QString newTemporaryDirectory();

/**
 * Whether to add a row to a test's data. Always true, unless CTest runs the program in several parts at once, which divide the
 * rows between them. Number a function's rows from 0. tests/CMakeLists.txt says which programs have how many parts.
 */
bool isInThisPart(int row);

/// main() for a test file: APP_TEST_MAIN(TestClass) followed by #include "test_<feature>.moc".
#define APP_TEST_MAIN(TestClass)                                                                                                                               \
    int main(int argc, char *argv[])                                                                                                                           \
    {                                                                                                                                                          \
        TestEnvironment environment;                                                                                                                           \
        QApplication application(argc, argv);                                                                                                                  \
        setUpApplication();                                                                                                                                    \
        QApplication::setQuitOnLastWindowClosed(false);                                                                                                        \
        TestClass test;                                                                                                                                        \
        return QTest::qExec(&test, argc, argv);                                                                                                                \
    }
