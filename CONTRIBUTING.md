# Contributions

Changes come as pull requests against `main`. A pull request has one subject, keeps the fast tests passing, and adds
a test for what it corrects.

## Where behavior comes from

Eigenkleid is written without the code and without the documentation of MathWorks. A contribution must keep that
true:

- Do not use, read or copy code from MathWorks, and do not use its documentation as a source.
- Do not copy code from GNU Octave, RunMat, or the packages that the test tools run.
- Take the behavior of the language from GNU Octave and RunMat as programs that you run, and from the tests of open
  source packages. Take an algorithm from its paper or book, and name it in a comment that starts with `Ref:`.
- Say in the pull request what the behavior is based on.

The file [CLAUDE.md](CLAUDE.md) has these rules in full, with the code style and the test levels. They hold for
people and for tools.

## License

A contribution has the Mozilla Public License 2.0, as the file that it changes.
