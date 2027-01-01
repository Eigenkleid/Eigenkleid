// Eigenkleid: a program of a user that needs each compiled part of the library.
// SPDX-License-Identifier: MPL-2.0
#include <filesystem>
#include <fstream>
#include <iostream>

#include "Eigenkleid.h"
#ifdef WITH_SMALL_BLOCKS
#include "Eigenkleid/SmallBlocks.h"
#endif
#ifdef EIGENKLEID_WITH_HDF5
#include <hdf5.h>
#endif

namespace {

int failures = 0;

void check(Eigenkleid::Interpreter<>& in, const std::string& part, const std::string& code) {
  std::string why;
  try {
    if (in.eval(code + ";").elementAs<double>(0) == 1) {
      std::cout << "part: " << part << "\n";
      return;
    }
    why = "another result";
  } catch (const Eigenkleid::Error& e) {
    why = e.message();
  }
  ++failures;
  std::cout << "FAILED: " << part << ": " << why << "\n";
}

#ifdef EIGENKLEID_WITH_HDF5
// The variable x = [1 2 3] in a MAT-file of version 7.3, which has a header of 512 bytes.
void writeVersion73(const std::string& file) {
  const hid_t create = H5Pcreate(H5P_FILE_CREATE);
  H5Pset_userblock(create, 512);
  const hid_t h = H5Fcreate(file.c_str(), H5F_ACC_TRUNC, create, H5P_DEFAULT);
  const hsize_t dims[] = {3, 1};
  const double values[] = {1, 2, 3};
  const hid_t space = H5Screate_simple(2, dims, nullptr), one = H5Screate(H5S_SCALAR), text = H5Tcopy(H5T_C_S1);
  H5Tset_size(text, 6);
  const hid_t x = H5Dcreate2(h, "x", H5T_NATIVE_DOUBLE, space, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
  H5Dwrite(x, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, values);
  const hid_t name = H5Acreate2(x, "MATLAB_class", text, one, H5P_DEFAULT, H5P_DEFAULT);
  H5Awrite(name, text, "double");
  H5Aclose(name), H5Tclose(text), H5Sclose(one);
  H5Dclose(x), H5Sclose(space), H5Fclose(h), H5Pclose(create);
  std::string header = "MATLAB 7.3 MAT-file";
  header.resize(124, ' ');
  std::fstream(file, std::ios::in | std::ios::out | std::ios::binary) << header << std::string("\0\2IM", 4);
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  if (argc > 2) Eigenkleid::setMexFolder(argv[2]);
  std::filesystem::create_directories(argv[1]);
  std::filesystem::current_path(argv[1]);
  Eigenkleid::Interpreter<> in;
  in.addPath(std::filesystem::current_path().string());
  check(in, "core", "A = [4 -2; 1 1]; isequal(round(A \\ [2; 3], 12), round([8; 10] / 6, 12)) && det(A) > 5");
  check(in, "regexp", "strcmp(regexprep('a1b22', '(?<=[a-z])\\d+', '#'), 'a#b#')");
#ifdef EIGENKLEID_WITH_IMAGES
  check(in, "images", "p = uint8(reshape(1:12, 2, 2, 3)); imwrite(p, 'p.png'); isequal(imread('p.png'), p)");
#endif
#ifdef EIGENKLEID_WITH_ARCHIVES
  check(in, "archives",
        "f = fopen('t.txt', 'w'); fwrite(f, 'some text'); fclose(f); gzip('t.txt'); delete('t.txt'); "
        "gunzip('t.txt.gz'); strcmp(fileread('t.txt'), 'some text')");
#endif
#ifdef EIGENKLEID_WITH_HDF5
  writeVersion73("v73.mat");
  check(in, "hdf5", "s = load('v73.mat'); isequal(s.x, [1 2 3])");
#endif
#ifdef EIGENKLEID_WITH_AUDIO
  check(in, "audio", "isstruct(audiodevinfo)");
#endif
#ifdef EIGENKLEID_WITH_MEX
  std::ofstream("twice.c") << "#include \"mex.h\"\n"
                              "void mexFunction(int nlhs, mxArray* plhs[], int nrhs, const mxArray* prhs[]) {\n"
                              "  (void)nlhs, (void)nrhs;\n"
                              "  plhs[0] = mxCreateDoubleScalar(2 * mxGetScalar(prhs[0]));\n}\n";
  check(in, "mex", "mex('twice.c'); twice(21) == 42");
#endif
#if defined(EIGENKLEID_WITH_METAL) || defined(EIGENKLEID_WITH_CUDA)
  check(in, "gpu", "g = gpuArray(single(magic(4))); isequal(gather(g * g), single(magic(4)^2))");
  std::cout << "a GPU is used: " << in.eval("canUseGPU;").elementAs<double>(0) << "\n";
#endif
#ifdef WITH_SMALL_BLOCKS
  std::cout << "small blocks: " << Eigenkleid::smallBlocksActive() << "\n";
#endif
  return failures ? 1 : 0;
}
