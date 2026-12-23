#include "repository/repository.h"

void Repository::changeLines(LineAction action, const LineSelection &selection, Callback<void> done) const
{
    const auto apply = [repository = *this, action, selection, done](const std::expected<FileDiff, GitError> &current) {
        if (!current) {
            done(std::unexpected(current.error()));
            return;
        }
        const std::expected<QByteArray, QString> patch = buildPartialPatch(selection, *current, action);
        if (!patch) {
            done(std::unexpected(GitError{.command = {}, .output = patch.error()}));
            return;
        }
        // The user's settings could otherwise correct whitespace, or let the patch match a file that differs in it.
        GitArguments arguments{"apply", "--whitespace=nowarn", "--no-ignore-whitespace"};
        if (action != LineAction::Discard) {
            arguments << "--cached";
        }
        repository.changeWithInput(arguments << "-", *patch, done);
    };
    const DiffOptions entireFile{.entireFile = true};
    readWithinChange<FileDiff>(
        [&](const Callback<FileDiff> &finished) {
            return loadFileDiff(selection.comparison, selection.file, entireFile, 0, finished);
        },
        apply);
}
