# Recipes for package managers

These files build Eigenkleid with Conan, vcpkg and Hunter. Eigenkleid is not yet in the registry of any of them, but each
recipe works from a checkout of this repository. All recipes take the source of a **tag** from GitHub, not the files of
the checkout.

## Status

| Registry | Published | Recipe tried with 0.2.0 on macOS (arm64) | On Linux (x86_64, GCC 16) |
|---|---|---|---|
| [ConanCenter](https://github.com/conan-io/conan-center-index) | no | static, shared, static with HDF5, and static with all optional parts off | static and shared, with the default options |
| [vcpkg](https://github.com/microsoft/vcpkg) | no | `arm64-osx` and `arm64-osx-dynamic` with all features, and `arm64-osx-release` without features | `x64-linux` without features and with all, and `x64-linux-dynamic` with all |
| [Hunter](https://github.com/cpp-pm/hunter) | no | Release, Debug with Release, and a universal build for arm64 and x86_64 | Release |

On Linux, each trial also built a small program that uses the package, and ran it. Eigenkleid was never built on Windows, so the recipes do not permit it.

## What is where

| Path | For |
|---|---|
| `hashes.sh` | writes the version, the address and the checksums of a tag into all recipes |
| `conan-center-index/recipes/eigenkleid/` | Conan: the folder for ConanCenter |
| `vcpkg/ports/eigenkleid/` | vcpkg: the port, also as an overlay |
| `hunter/` | Hunter: the files for its repository, at the same paths |

After the push of a new tag, write it into the recipes, look at the changes, try the recipes and commit them:

```bash
packaging/hashes.sh v0.2.1
```

No registry follows the tags of this repository: each release needs a pull request in each of them.

## What the recipes build

Only the library, without the command-line program, the tests and the benchmarks. A build of one configuration takes two
to six minutes on an Apple computer with four jobs. One compiler process can need more than 3 GB of memory with Apple
clang, and 4.4 GB in a Debug build. With GCC 16 on Linux, a Release build needs 4.7 GiB for the library, and 6.3 GiB for
the test program of the Conan recipe that has the interpreter in headers.

* **Targets:** `Eigenkleid::eigenkleid`, the compiled interpreter, and `Eigenkleid::Eigenkleid`, the one in headers, after
  `find_package(Eigenkleid CONFIG REQUIRED)`, the same as after an installation from source.
* **Eigen:** Conan and vcpkg have Eigen 5.0.1, and the recipes use it. A build from source uses a later commit of Eigen.
  With 5.0.1 one fault is known: `qz` of some real pairs with equal eigenvalues ends with the error `qz:noConvergence`,
  and so does `lqr` for such a system. That is the only test of this repository that fails with it.
* **Isocline** is only for the command-line program, so no recipe needs it.

| Part | Conan option (default) | vcpkg feature (none is a default) | Hunter |
|---|---|---|---|
| zip, gzip and tar files | `with_miniz` (True) | `archives` | yes |
| sound | `with_miniaudio` (True) | `audio` | yes |
| image files | `with_stb` (True) | `images` | yes |
| MEX files | `with_mex` (True) | `mex` | yes |
| MAT-files of version 7.3 | `with_hdf5` (False) | `hdf5` | no |
| Apple GPU | `with_metal` (True) | always on macOS | always on macOS |

## Try a recipe from a checkout

**Conan** 2.0.9 or later:

```bash
conan create packaging/conan-center-index/recipes/eigenkleid/all --version=0.2.1 --build=missing
```

`-o "&:shared=True"` makes a shared library. The recipe then takes a shared PCRE2 too, because the library and the program
must have the same copy of it.

**vcpkg**, with the port as an overlay. In a project with a `vcpkg.json`, `vcpkg-configuration.json` can name the folder
in `overlay-ports`.

```bash
vcpkg install "eigenkleid[archives,audio,hdf5,images,mex]" --overlay-ports=packaging/vcpkg/ports
```

**Hunter** has no overlays. In a clone of Hunter with its submodule `gate`:

1. Copy `cmake/projects`, `examples` and `docs` of `packaging/hunter` over the folders of the clone.
2. Put the line of `packaging/hunter/cmake/configs/Eigenkleid.cmake` into `cmake/configs/default.cmake`, after the line of
   `Eigen`. Hunter stops when the lines are not in alphabetical order.
3. Build the example in the clone:

```bash
cmake -S examples/Eigenkleid -B _testing -DCMAKE_BUILD_TYPE=Release -DHUNTER_CONFIGURATION_TYPES=Release
```

## Submit to a registry

One GitHub account is sufficient for all three. Only its owner can sign an agreement.

### What the registries can object to

These points come from the rules of the registries, as of January 2027.

| Point | ConanCenter | vcpkg | Hunter |
|---|---|---|---|
| Maturity | no library with a public history of only weeks, without users other than the author, or with much new code that no other person has reviewed; for an exception, first open an issue | a release that is six months old, or six months of public development | no rule |
| Platforms | `validate()` refuses Windows; the other builds of its CI run | `supports` names Linux, macOS and FreeBSD; its CI skips the others | the CI also builds for Windows, Android and iOS, so `ci/matrix.json` replaces its list |
| Compilers | GCC 11, and Apple Clang 13, which was not tried | those of its CI images | those in `ci/matrix.json` |
| Dependencies | all there | all there | Eigen 3.4.0 and PCRE2 10.33 are too old, so the build downloads its pinned versions |
| Agreement | the CLA of Conan | the CLA of Microsoft | none |

The public repository of Eigenkleid is from December 2026, so ConanCenter and vcpkg will probably not accept it before
the middle of 2027. Until then the overlay and `conan create` do the same work.

### ConanCenter

1. Read [the criteria for new recipes](https://github.com/conan-io/conan-center-index/blob/master/docs/adding_packages/inclusion_criteria_for_new_recipes.md).
   When Eigenkleid does not meet them yet, open an issue in place of a pull request.
2. Fork and clone `conan-io/conan-center-index`, and copy the folder `eigenkleid` to `recipes/eigenkleid`, without the
   files that `conan create` leaves in `test_package`.
3. Try it there: `conan create recipes/eigenkleid/all --version=X.Y.Z`.
4. Open a pull request with the title `eigenkleid/X.Y.Z: add recipe`, and sign the CLA when the bot asks for it. Two
   maintainers must approve it.

### vcpkg

1. Fork and clone `microsoft/vcpkg`, and copy the folder `eigenkleid` to `ports/eigenkleid`.
2. Try it: `./vcpkg install eigenkleid`, and with all features.
3. Commit the port, then write its version with `./vcpkg x-add-version eigenkleid`, and commit the two files that change in
   `versions/`.
4. Open a draft pull request with the title `[eigenkleid] Add new port`, and answer the bot of the CLA. Make it ready for
   review when its CI passes.

### Hunter

1. Fork and clone `cpp-pm/hunter`, and do the steps of the trial above.
2. Open a pull request with the title `Add Eigenkleid X.Y.Z`. Then write its number in place of `N` in
   `docs/packages/pkg/Eigenkleid.rst`.

A newer Eigen and a newer PCRE2 in Hunter would be better than the downloads: each needs a pull request of its own there
first.
