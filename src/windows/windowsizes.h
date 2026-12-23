#pragma once

class QDialog;
class QSplitter;
class QWidget;

/// Sizes a window for so many average characters and lines of its font, or for the screen if that is smaller.
void resizeToText(QWidget *window, int characters, int lines);

/// The width of so many average characters of a widget's font.
int textWidth(const QWidget *widget, int characters);

/// The height of so many lines of a widget's font.
int textHeight(const QWidget *widget, int lines);

/// Places the border between a tab's list and its text as the user left it, and saves it under this name when they move it.
void rememberDetailSplitter(QSplitter *splitter, const char *setting);

/// Keeps a dialog high enough for its wrapped text, whatever its width and font. Qt ignores wrapping in a window's smallest
/// size, and doesn't open a dialog higher than two thirds of the screen, so that its contents could overlap.
void keepContentsVisible(QDialog *dialog);
