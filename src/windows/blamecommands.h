#pragma once

class BlameView;
class SecondaryWindow;

/// Adds the commands about blamed lines to a window that has a BlameView: to its tool bar, its keys and its text's context menu.
void addBlameCommands(SecondaryWindow *window, BlameView *view);
