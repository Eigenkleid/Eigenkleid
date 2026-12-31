// Interpreter<Config>: image functions, imread, imwrite and imfinfo.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"
#include "Eigenkleid/Images.h"

namespace {

namespace fs = std::filesystem;

// The numbers are from RunMat, and for the shapes, distances and labels from the definitions; SciPy's ndimage agrees.
TEST(Interp, ImageFiltersAndSizes) {
  Classes c;
  c("A = magic(4); h = [1 2 3; 4 5 6; 7 8 10]; near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < "
    "1e-13 * max(1, max(abs(y(:)))))");
  expectTrue(
      c,
      {
          "isequal(imfilter(A, h), [242 315 338 211; 271 343 406 247; 302 454 413 223; 143 217 192 95])",
          "isequal(imfilter(A, h, 'conv'), [109 165 140 129; 236 369 328 276; 212 376 439 307; 197 342 365 251])",
          "isequal(imfilter(A, h, 'replicate'), [395 344 385 437; 370 343 406 454; 371 454 413 329; 368 507 420 260])",
          "isequal(imfilter(A, h, 'symmetric'), imfilter(A, h, 'replicate'))",
          "isequal(imfilter(A, h, 'circular', 'same', 'corr'), [401 392 385 386; 400 343 406 415; 365 454 413 332; 398 "
          "375 360 431])",
          "isequal(imfilter(A, h, 'full'), conv2(A, rot90(h, 2))) && isequal(imfilter(A, h, 5), [327 345 368 321; 331 "
          "343 406 342; 362 454 413 318; 293 342 317 265])",
          "isequal(imfilter(A, [1 2; 3 4]), [79 81 91 37; 82 76 92 44; 91 121 79 15; 32 44 17 1]) && "
          "isequal(imfilter(A, "
          "[1 2; 3 4], 'conv'), [91 49 79 68; 78 94 88 56; 79 89 91 50; 58 101 63 4])",
          "b = imfilter(uint8([1 2 3; 100 200 250]), [0.5 0.5]); isa(b, 'uint8') && isequal(b, uint8([2 3 2; 150 225 "
          "125])) && isequal(imfilter(uint8([200 200]), [1 1]), uint8([255 200]))",
          "islogical(imfilter(A > 8, [1 1])) && isequal(size(imfilter(cat(3, A, A), h)), [4 4 2]) && "
          "isempty(imfilter([], h))",
          "near(fspecial('gaussian', [2 2], 1), ones(2) / 4) && near(fspecial('average', [2 3]), ones(2, 3) / 6)",
          "g = fspecial('gaussian'); near(g([1 2 5]), [0.011343736558495 0.083819505802211 0.619347030557177])",
          "near(fspecial('laplacian'), [1 4 1; 4 -20 4; 1 4 1] / 6) && near(fspecial('unsharp'), [-1 -4 -1; -4 26 -4; "
          "-1 -4 -1] / 6) && isequal(fspecial('sobel'), [1 2 1; 0 0 0; -1 -2 -1])",
          "near(imresize(A, 0.5), 8.5 * ones(2)) && isequal(imresize(A, 0.5, 'nearest'), [11 8; 14 1])",
          "near(imresize([1 2; 3 4], 2), [0.71875 1.015625 1.609375 1.90625; 1.3125 1.609375 2.203125 2.5; 2.5 "
          "2.796875 "
          "3.390625 3.6875; 3.09375 3.390625 3.984375 4.28125])",
          "near(imresize([1 2; 3 4], 2, 'bilinear'), [1 1.25 1.75 2; 1.5 1.75 2.25 2.5; 2.5 2.75 3.25 3.5; 3 3.25 3.75 "
          "4])",
          "near(imresize(A, [2 3], 'bilinear', 'Antialiasing', false), [9.833333333333334 6.5 9.833333333333334; "
          "7.166666666666666 10.5 7.166666666666666])",
          "near(imresize([1 2; 3 4], [3 NaN]), [19 32.666666666666664 46.333333333333336; 46.333333333333336 60 "
          "73.66666666666667; 73.66666666666667 87.33333333333333 101] / 24)",
          "isequal(size(imresize(zeros(5, 7, 3), 0.5)), [3 4 3]) && isequal(size(imresize(zeros(30, 40), 0.1)), [3 4]) "
          "&& isa(imresize(uint8(A), 2), 'uint8') && islogical(imresize(A > 8, 2))",
          "[n, x] = imhist(uint8([0 42 43 127 128 212 213 255]), 4); isequal(n, [2; 2; 2; 2]) && isequal(x, [0; 85; "
          "170; "
          "255]) && isequal(imhist([true false true]), [1; 2]) && isequal(imhist([1 2 2], jet(3)), [1; 2; 0])",
          "isequal(mat2gray([1 2 3]), [0 0.5 1]) && isequal(mat2gray(uint8([0 64 255]), [0 128]), [0 0.5 1])",
      });
  EXPECT_EQ(c("imfilter(uint8([1 2]), [1 1], 'valid')"), "error Eigenkleid:imfilter:badOption");
  EXPECT_EQ(c("fspecial('disk', 5)"), "error Eigenkleid:fspecial:badOption");
  EXPECT_EQ(c("imresize(A, 2, 'lanczos3')"), "error Eigenkleid:imresize:badOption");
  EXPECT_EQ(c("imresize(A, -1)"), "error Eigenkleid:imresize:badInput");
}

TEST(Interp, ImageShapes) {
  Classes c;
  c("rand('twister', 3); w = rand(12, 9) > 0.9; [X, Y] = ndgrid(1:12, 1:9); [p, q] = find(w); dx = abs(X(:) - p'); dy "
    "= abs(Y(:) - q'); u = @(d) reshape(min(d, [], 2), 12, 9)");
  expectTrue(
      c,
      {
          "s = strel('disk', 2); isequal(s.Neighborhood, logical([0 0 1 0 0; 0 1 1 1 0; 1 1 1 1 1; 0 1 1 1 0; 0 0 1 0 "
          "0])) && isequal(strel('disk', 2, 0).Neighborhood, s.Neighborhood)",
          "s = strel('sphere', 1); sum(s.Neighborhood(:)) == 7 && s.Dimensionality == 3 && isequal(strel('square', "
          "3).Neighborhood, true(3)) && isequal(strel(ones(2, 3)).Neighborhood, true(2, 3))",
          "a = zeros(5); a(3, 3) = 1; isequal(imdilate(a, strel('disk', 1)), double(strel('diamond', "
          "2).Neighborhood & conv2(a, [0 1 0; 1 1 1; 0 1 0], 'same')))",
          // The middle of an even size is before the half; a dilation reflects the neighborhood, an erosion does not.
          // An element without neighbors in the image gets the lowest value.
          "isequal(imdilate([0 0 1 0 0], [1 1]), [0 0 1 1 0]) && isequal(imerode([1 1 1 0 1], [1 1]), [1 1 0 0 1]) && "
          "isequal(imdilate([0 0 1 0 0], [0 0 1]), [-Inf 0 0 1 0])",
          "isequal(imdilate([3 1 2], true(3)), [3 3 2]) && isequal(imerode(uint8([3 1 2]), true(3)), uint8([1 1 1])) "
          "&& "
          "islogical(imdilate(w, true(3)))",
          "b = rand(20) > 0.6; e = strel('disk', 2); o = imopen(b, e); f = imclose(b, e); all(b(o)) && all(f(b)) && "
          "isequal(imopen(o, e), o) && isequal(imclose(f, e), f)",
          "v = rand(6, 5, 4); m = true(3, 3, 3); m(2, 2, 2) = false; k = v > imdilate(v, m); ok = true; for j = "
          "find(k)', [x, y, z] = ind2sub(size(v), j); n = v(max(x-1, 1):min(x+1, 6), max(y-1, 1):min(y+1, 5), max(z-1, "
          "1):min(z+1, 4)); ok = ok && sum(n(:) >= v(j)) == 1; end, ok && any(k(:))",
          "[d, i] = bwdist(w); isa(d, 'single') && isa(i, 'uint32') && isequal(d, single(u(sqrt(dx .^ 2 + dy .^ 2)))) "
          "&& all(w(i(:))) && isequal(single(hypot(X(:) - X(i(:)), Y(:) - Y(i(:)))), d(:))",
          "isequal(bwdist(w, 'cityblock'), single(u(dx + dy))) && isequal(bwdist(w, 'chessboard'), single(u(max(dx, "
          "dy))))",
          "max(max(abs(bwdist(w, 'quasi-euclidean') - u(max(dx, dy) + (sqrt(2) - 1) * min(dx, dy))))) < 1e-6",
          "[d, i] = bwdist(zeros(2)); all(isinf(d(:))) && ~any(i(:)) && isequal(bwdist(true(2)), zeros(2, 'single'))",
          "t = zeros(3, 3, 3); t(1, 1, 1) = 1; d = bwdist(t); d(3, 3, 3) == single(sqrt(12)) && isempty(bwdist([]))",
          "[L, n] = bwlabel([1 0 1; 0 1 0; 0 0 1], 4); n == 4 && isequal(L, [1 0 3; 0 2 0; 0 0 4])",
          "[L, n] = bwlabel([1 0 1; 0 1 0; 0 0 1]); n == 1 && isequal(L, [1 0 1; 0 1 0; 0 0 1])",
      });
  EXPECT_EQ(c("strel('ball', 2)"), "error Eigenkleid:strel:badOption");
  EXPECT_EQ(c("bwdist(w, 'x')"), "error Eigenkleid:bwdist:badOption");
  EXPECT_EQ(c("bwlabel(w, 6)"), "error Eigenkleid:bwlabel:badInput");
}

TEST(Interp, LabColorsAndImshow) {
  Classes c;
  expectTrue(
      c,
      {
          "isequal(rgb2lab([1 1 1; 0 0 0]), [100 0 0; 0 0 0]) || max(max(abs(rgb2lab([1 1 1; 0 0 0]) - [100 0 0; 0 0 "
          "0]))) < 1e-12",
          // RunMat has rounded constants.
          "max(abs(rgb2lab(uint8([255 0 0])) - [53.2408 80.0925 67.2032])) < 5e-3",
          "x = rand(4, 3, 3); max(abs(reshape(lab2rgb(rgb2lab(x)) - x, [], 1))) < 1e-14 && isa(rgb2lab(single(x)), "
          "'single')",
          "isequal(lab2rgb([70 5 10], 'OutputType', 'uint8'), uint8([188 167 153]))",
          "h = figure('Visible', 'off'); k = imshow(uint8(magic(4))); a = gca; isequal(a.CLim, [0 255]) && "
          "strcmp(a.Visible, 'off') && strcmp(a.YDir, 'reverse') && isequal(a.XLim, [0.5 4.5]) && "
          "isequal(a.DataAspectRatio, [1 1 1]) && strcmp(k.CDataMapping, 'scaled') && isequal(colormap(a), gray(256))",
          "k = imshow(magic(4), []); isequal(get(gca, 'CLim'), [1 16]) && isequal(k.CData, magic(4))",
          "imshow(magic(4), 'DisplayRange', [2 5]); isequal(get(gca, 'CLim'), [2 5])",
          "o = colororder; colororder([1 0 0; 0 1 0]); isequal(colororder, [1 0 0; 0 1 0]) && isequal(size(o), [7 3])",
          "colororder(gca, 'default'); isequal(colororder(gcf), o)",
          "k = imshow(magic(4), jet(16)); strcmp(k.CDataMapping, 'direct') && isequal(colormap(gca), jet(16))",
          "imshow(ones(3), 'XData', [1 10], 'YData', [2 5]); isequal(get(gca, 'YLim'), [1.25 5.75])",
          "k = imshow(rand(3, 3, 3)); strcmp(k.CDataMapping, 'direct')",
          "close(h); true",
      });
  EXPECT_EQ(c("imshow()"), "error Eigenkleid:narginchk:notEnoughInputs");
  EXPECT_EQ(c("imshow({'cell'})"), "error Eigenkleid:imshow:badInput");
  EXPECT_EQ(c("imshow(ones(3, 3, 3, 'int16'))"), "error Eigenkleid:imshow:badInput");
  EXPECT_EQ(c("imshow(ones(4, 4, 4))"), "error Eigenkleid:imshow:badInput");
  EXPECT_EQ(c("imshow('nofile.png')"), "error Eigenkleid:imread:fileNotFound");
}

#ifdef EIGENKLEID_WITH_IMAGES

// Small pictures as the bytes of their files, made with zlib and not with Eigenkleid.
const std::pair<const char*, const char*> pictures[] = {
    {"g2.png",
     "89504e470d0a1a0a0000000d494844520000000400000001020000000096e748b00000000a4944415478da63900600001d00"
     "1c237c8fac0000000049454e44ae426082"},
    {"g4.png",
     "89504e470d0a1a0a0000000d4948445200000003000000010400000000fb7ba6690000000b4944415478da6360fd000000fd"
     "00f63995631d0000000049454e44ae426082"},
    {"filters.png",
     "89504e470d0a1a0a0000000d4948445200000002000000050802000000e0d1aacb000000054944415478da63609013a426a0"
     "0000002649444154b78bad99cdc8aeed9f9393c3242a25afa2a9c76ce89d129798cc626866ede0ea0500884a07dd75117e93"
     "0000000049454e44ae426082"},
    {"adam7.png",
     "89504e470d0a1a0a0000000d4948445200000009000000090800000001b2fd695a0000006c4944415478da6360e060088860"
     "60610861d0d03160606263d0d263080a63101193909261b0b17370726160646665671015979466d0d4d6d567b0b577746608"
     "0c0e0d67e0e2e6e1e5e31710146290935750545256515563303236313533b7b0b4627073f7f0f4f2f6f1f5030054de0ded62"
     "9666b00000000049454e44ae426082"},
    {"p2.png",
     "89504e470d0a1a0a0000000d4948445200000003000000010203000000668efc2700000009504c5445ff000000ff000000ff"
     "2d4acd8a0000000a4944415478da6368010000860085117db75b0000000049454e44ae426082"},
    {"p1.png",
     "89504e470d0a1a0a0000000d4948445200000003000000010103000000212e86f700000006504c5445ff000000ff00d287ef"
     "710000000a4944415478da637000000042004184bf8e620000000049454e44ae426082"},
    {"trns.png",
     "89504e470d0a1a0a0000000d49484452000000030000000108030000002c3ee48600000009504c5445ff000000ff000000ff"
     "2d4acd8a0000000274524e5300809b2b4e180000000c4944415478da636062600400000b00046a681d200000000049454e44"
     "ae426082"},
    {"key.png",
     "89504e470d0a1a0a0000000d4948445200000002000000010800000000d14920560000000274524e530007e8f7589b000000"
     "0b4944415478da6360e70000001900101db99fac0000000049454e44ae426082"},
    {"gif.gif",
     "47494638396103000100810000ff000000ff000000ff0909092c0000000003000100000203149802002c0000000003000100"
     "0002034cb802003b"}};

std::string bytesOf(const std::string& hex) {
  std::string s;
  for (size_t k = 0; k + 1 < hex.size(); k += 2) s += char(std::stoi(hex.substr(k, 2), nullptr, 16));
  return s;
}

// The current folder of the test is a new one with the pictures above; d is its name.
struct ImageFiles : ::testing::Test {
  fs::path dir = fs::temp_directory_path() / ("eigenkleid_images_" + std::to_string(std::random_device{}()));
  fs::path before = fs::current_path();
  Classes c;
  ImageFiles() {
    fs::create_directories(dir);
    fs::current_path(dir);
    for (const auto& p : pictures) write(p.first, bytesOf(p.second));
    c("d = '" + dir.generic_string() + "/'; f = [d 'x.png']; g = uint8([0 1 2; 253 254 255]); 1");
  }
  ~ImageFiles() override {
    std::error_code ec;
    fs::current_path(before, ec);
    fs::remove_all(dir, ec);
  }
  void write(const std::string& name, const std::string& bytes) {
    std::ofstream(dir / name, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
  }
};

TEST_F(ImageFiles, ReadPng) {
  expectTrue(
      c, {"a = imread('g2.png'); isa(a, 'uint8') && isequal(a, [0 85 170 255])",
          "isequal(imread('g4.png'), [0 85 255]) && isequal(imread('g4', 'png'), [0 85 255])",
          "a = imread('filters.png'); isequal(size(a), [5 2 3]) && isequal(a(:, 1, 1), [0; 7; 28; 63; 112]) && "
          "isequal(a(:, 2, 3), [155; 187; 233; 37; 111])",
          "a = imread('adam7.png'); isequal(a, 10 * (0:8)' + (0:8))",
          "[a, m, t] = imread('p2.png'); isa(a, 'uint8') && isequal(a, [2 0 1]) && isequal(m, eye(3)) && isempty(t)",
          "[a, m] = imread('p1.png'); islogical(a) && isequal(a, [0 1 0]) && isequal(m, [1 0 0; 0 1 0])",
          "[a, m, t] = imread('trns.png'); isequal(a, [2 0 1]) && isequal(m, eye(3)) && isequal(t, uint8([255 0 128]))",
          "[a, m, t] = imread('key.png'); isequal(a, [7 8]) && isempty(m) && isequal(t, uint8([0 255]))",
          "isequal(imread('adam7.png', 'PixelRegion', {[2 3], [1 4 9]}), [10 14 18; 20 24 28])",
          "isequal(importdata([d 'g2.png']), uint8([0 85 170 255]))"});
}

TEST_F(ImageFiles, ReadGif) {
  expectTrue(
      c, {"[a, m] = imread('gif.gif'); isa(a, 'uint8') && isequal(a, [2 0 1]) && isequal(m, [eye(3); [9 9 9] / 255])",
          "isequal(imread('gif.gif', 2), [1 1 3]) && isequal(imread('gif.gif', 'Index', 2), [1 1 3])",
          "a = imread('gif.gif', 'Frames', 'all'); isequal(size(a), [1 3 1 2]) && isequal(a(:, :, 1, 2), [1 1 3])",
          "q = imfinfo('gif.gif'); numel(q) == 2 && strcmp(q(2).ColorType, 'indexed')"});
  EXPECT_EQ(c("imread('gif.gif', 3)"), "error Eigenkleid:imread:badFrame");
}

TEST_F(ImageFiles, WriteAndReadPng) {
  expectTrue(
      c,
      {"imwrite(g, f); isequal(imread(f), g) && isa(imread(f), 'uint8')",
       "x = uint16([0 1 256; 65535 4 300]); imwrite(x, f); isequal(imread(f), x) && isa(imread(f), 'uint16')",
       "x = eye(3, 11) > 0; imwrite(x, f); isequal(imread(f), x) && islogical(imread(f))",
       "x = uint8(reshape(mod((0:179) .^ 2, 251), 10, 6, 3)); imwrite(x, f); isequal(imread(f), x)",
       "imwrite([0 0.5 1; -1 2 NaN], f); a = imread(f); isa(a, 'uint8') && isequal(a, [0 128 255; 0 255 0])",
       "imwrite([0 0.5 1], f, 'BitDepth', 16); a = imread(f); isa(a, 'uint16') && isequal(a, [0 32768 65535])",
       "imwrite(g, f, 'Alpha', [0 0.5 1; 1 1 0]); [a, m, t] = imread(f); isequal(a, g) && isempty(m) && isequal(t, "
       "uint8([0 128 255; 255 255 0]))",
       "x = rand(4, 5, 3); imwrite(x, f, 'Alpha', x(:, :, 1), 'BitDepth', 16); [a, ~, t] = imread(f); isequal(a, "
       "uint16(65535 * x)) && isequal(t, a(:, :, 1))",
       "imwrite([1 2 3], [0 0 1; 0 1 0; 1 0 0], f); [a, m] = imread(f); isequal(a, uint8([0 1 2])) && isequal(m, [0 0 "
       "1; "
       "0 1 0; 1 0 0])",
       "imwrite(uint8([0 2]), eye(3), f, 'Transparency', [0 1]); [a, ~, t] = imread(f); isequal(a, [0 2]) && "
       "isequal(t, uint8([0 255]))",
       "imwrite(logical([0 1 1]), [1 0 0; 0 0 1], f); [a, m] = imread(f); islogical(a) && isequal(a, [0 1 1]) && "
       "isequal(m, [1 0 0; 0 0 1])",
       "warning('off', 'Eigenkleid:imwrite:smallMap'); imwrite([1 4], eye(3), f); [a, m] = imread(f); isequal(a, [0 "
       "3]) "
       "&& isequal(m, [eye(3); 0 0 0])",
       "imwrite(g, [d 'noext'], 'png'); isequal(imread([d 'noext']), g)"});
}

TEST_F(ImageFiles, WriteAndReadOtherFormats) {
  expectTrue(
      c,
      {"x = uint8(reshape(0:104, 5, 7, 3)); imwrite(x, [d 'x.bmp']); isequal(imread([d 'x.bmp']), x)",
       "imwrite(g, [d 'x.bmp']); [a, m] = imread([d 'x.bmp']); isequal(a, g) && isempty(m)",
       "imwrite([1 2 3; 3 2 1], eye(3), [d 'x.bmp']); [a, m] = imread([d 'x.bmp']); isequal(a, [0 1 2; 2 1 0]) && "
       "isequal(m(1:3, :), eye(3))",
       "x = eye(3, 11) > 0; imwrite(x, [d 'x.bmp']); a = imread([d 'x.bmp']); islogical(a) && isequal(a, x)",
       "x = uint8(reshape(0:104, 5, 7, 3)); imwrite(x, [d 'x.ppm']); isequal(imread([d 'x.ppm']), x)",
       "imwrite(g, [d 'x.pgm']); isequal(imread([d 'x.pgm']), g)",
       "[p, q] = meshgrid(0:39, 0:23); x = uint8(cat(3, 5 * p, 9 * q, 100 + p + q)); imwrite(x, [d 'x.jpg'], "
       "'Quality', "
       "100); a = imread([d 'x.jpg']); isequal(size(a), [24 40 3]) && max(abs(double(a(:)) - double(x(:)))) < 12",
       "imwrite(x(:, :, 1), [d 'x.jpeg']); a = imread([d 'x.jpeg']); isequal(size(a), [24 40]) && "
       "max(max(abs(double(a) - double(x(:, :, 1))))) < 20",
       "imwrite([1 2], [1 0 0; 0 0 1], [d 'x.ppm']); isequal(imread([d 'x.ppm']), cat(3, [255 0], [0 0], [0 255]))"});
}

TEST_F(ImageFiles, Info) {
  expectTrue(
      c,
      {"q = imfinfo('filters.png'); strcmp(q.Format, 'png') && isequal([q.Width q.Height q.BitDepth], [2 5 24])",
       "strcmp(q.ColorType, 'truecolor') && isempty(q.Colormap) && q.FileSize == 112 && exist(q.Filename, 'file') == 2",
       "q = imfinfo('p2', 'png'); strcmp(q.ColorType, 'indexed') && isequal(q.Colormap, eye(3))",
       "imwrite(zeros(3, 4), [d 'y.jpg']); q = imfinfo([d 'y.jpg']); strcmp(q.Format, 'jpg') && isequal([q.Width "
       "q.Height q.BitDepth], [4 3 8]) && strcmp(q.ColorType, 'grayscale')"});
}

TEST_F(ImageFiles, Errors) {
  EXPECT_EQ(c("imread('nofile.png')"), "error Eigenkleid:imread:fileNotFound");
  EXPECT_EQ(c("imfinfo('nofile.png')"), "error Eigenkleid:imfinfo:fileNotFound");
  EXPECT_EQ(c("imwrite(g, [d 'x.tif'])"), "error Eigenkleid:imwrite:badFormat");
  EXPECT_EQ(c("imwrite(g, [d 'no/folder.png'])"), "error Eigenkleid:imwrite:cannotWrite");
  for (const char* code : {"imread", "imread(5)", "imfinfo", "imfinfo(5)", "imfinfo('g2.png', 5)", "imwrite",
                           "imwrite(g)", "imwrite(g, eye(3))", "imwrite(g, [], f)", "imwrite(g, [d 'x'])",
                           "imwrite([], f)", "imwrite(sparse(eye(2)), f)", "imwrite(int16(g), f)", "imwrite({1}, f)",
                           "imwrite(1i, f)", "imwrite(ones(2, 2, 4), f)", "imwrite(g, f, 'Alpha', 1)",
                           "imwrite([0 1], eye(3), f)", "imwrite(g, f, 'BitDepth', 7)"})
    EXPECT_EQ(c(code).substr(0, 16), "error Eigenkleid") << code;
  write("text.png", "This is not a picture.");
  EXPECT_EQ(c("imread('text.png')"), "error Eigenkleid:image:badFormat");
}

// Each cut and each changed byte gives an error or a picture, and never more.
TEST_F(ImageFiles, DamagedFiles) {
  c("imwrite(uint8(magic(4)), [d 'x.bmp']); imwrite(rand(9), [d 'gray.jpg']); imwrite(rand(9, 9, 3), [d 'x.jpg']); "
    "imwrite(rand(3, 3, 3), [d 'color.bmp']); imwrite(rand(3, 3, 3), [d 'x.ppm']); 1");
  {
    std::ifstream in(dir / "color.bmp", std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), {});
    write("top.bmp", s.replace(22, 4, std::string("\xFD\xFF\xFF\xFF", 4)));
  }
  for (const char* name : {"filters.png", "adam7.png", "p2.png", "gif.gif", "x.bmp", "x.jpg", "gray.jpg", "top.bmp",
                           "color.bmp", "x.ppm"}) {
    std::ifstream in(dir / name, std::ios::binary);
    const std::string whole((std::istreambuf_iterator<char>(in)), {});
    ASSERT_FALSE(whole.empty());
    const auto decode = [](const std::string& s) {
      try {
        // A buffer of the exact size, so that the sanitizers find each read after its end.
        const std::unique_ptr<char[]> exact(new char[s.size()]);
        std::copy(s.begin(), s.end(), exact.get());
        Eigenkleid::images::decode({exact.get(), s.size()});
      } catch (const Eigenkleid::Error&) {
        return false;
      }
      return true;
    };
    EXPECT_TRUE(decode(whole)) << name;
    for (size_t k = 0; k < whole.size(); ++k) {
      const bool cut = decode(whole.substr(0, k));
      if (whole[1] == 'P') {
        EXPECT_FALSE(cut) << name << k;
      }
      std::string s = whole;
      s[k] = char(s[k] ^ 0x15);
      const bool changed = decode(s);
      if (whole[1] == 'P') {
        EXPECT_FALSE(changed) << name << k;
      }
    }
  }
}

std::string number(uint32_t v, int bytes, bool bigEndian = false) {
  std::string s;
  for (int k = 0; k < bytes; ++k) s += char(v >> 8 * (bigEndian ? bytes - 1 - k : k));
  return s;
}

// The header of a picture shows its size, so a picture over the limit is not decoded.
TEST_F(ImageFiles, ElementLimit) {
  c("x = uint8(reshape(mod(0:1172, 256), 23, 17, 3)); imwrite(x, 'c.png'); imwrite(x, 'c.bmp'); imwrite(x, 'c.jpg'); "
    "imwrite(x, 'c.ppm'); imwrite(x(:, :, 1), 'c.pgm'); imwrite(x(:, :, 1), 'gray.bmp'); 1");
  const double old = Eigenkleid::maxElements();
  for (const char* name : {"c.png", "c.bmp", "c.jpg", "c.ppm", "c.pgm", "gray.bmp", "gif.gif"}) {
    const std::string file = std::string("('") + name + "')";
    const double size = std::string(name) == "gif.gif" ? 6 : name[0] == 'g' || name[3] == 'g' ? 391 : 1173;
    Eigenkleid::setMaxElements(size - 1);
    EXPECT_EQ(c("imread" + file), "error Eigenkleid:array:SizeLimitExceeded") << name;
    if (size > 300) {
      EXPECT_EQ(c("q = imfinfo" + file + "; q(1).Width > 1"), "logical 1x1 1") << name;
    }
    Eigenkleid::setMaxElements(size);
    EXPECT_EQ(c("numel(imread" + file + ") > 2"), "logical 1x1 1") << name;
    Eigenkleid::setMaxElements(old);
  }
}

// A small file with a changed size field cannot request much memory.
TEST_F(ImageFiles, DamagedSize) {
  c("x = uint8(reshape(mod(0:1172, 256), 23, 17, 3)); imwrite(x, 'c.png'); imwrite(x, 'c.bmp'); imwrite(x, 'c.jpg'); "
    "imwrite(x, 'c.ppm'); imwrite(x(:, :, 1), 'gray.bmp'); 1");
  const auto changed = [&](const std::string& name, size_t at, const std::string& field) {
    std::ifstream in(dir / name, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), {});
    in.close();
    write("bad", s.replace(at, field.size(), field));
    return c("imread('bad')");
  };
  const std::string corrupt = "error Eigenkleid:image:corruptFile", large = "error Eigenkleid:array:SizeLimitExceeded";
  for (const char* name : {"c.bmp", "gray.bmp"}) {
    EXPECT_EQ(changed(name, 22, number(10000, 4)), corrupt) << name;
    EXPECT_EQ(changed(name, 22, number(100000000, 4)), large) << name;
    EXPECT_EQ(changed(name, 18, number(0xFFFFFFEFu, 4)), corrupt) << name;
    EXPECT_EQ(c("imfinfo('bad')"), corrupt) << name;
    EXPECT_EQ(changed(name, 22, number(0x80000000u, 4)), corrupt) << name;
    EXPECT_EQ(changed(name, 18, number(0x7FFFFFFFu, 4) + number(0x7FFFFFFFu, 4)), large) << name;
    EXPECT_EQ(c("try, imread('bad'); catch e, end; contains(e.message, '-')"), "logical 1x1 0") << name;
  }
  const auto crc = [](const std::string& s) {
    uint32_t v = ~0u;
    for (const char x : s) {
      v ^= static_cast<unsigned char>(x);
      for (int k = 0; k < 8; ++k) v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0u);
    }
    return ~v;
  };
  const auto png = [&](uint32_t width) {
    const std::string part = "IHDR" + number(width, 4, true) + number(17, 4, true) + std::string("\x08\x02\0\0\0", 5);
    return part + number(crc(part), 4, true);
  };
  EXPECT_EQ(changed("c.png", 12, png(100000)), corrupt);
  EXPECT_EQ(changed("c.png", 12, png(100000000)), large);
  std::ifstream in(dir / "c.jpg", std::ios::binary);
  const std::string jpeg((std::istreambuf_iterator<char>(in)), {});
  const size_t frame = jpeg.find("\xFF\xC0");
  ASSERT_NE(frame, std::string::npos);
  EXPECT_EQ(changed("c.jpg", frame + 5, number(12000, 2, true) + number(12000, 2, true)), corrupt);
  EXPECT_EQ(changed("c.jpg", frame + 5, number(65000, 2, true) + number(65000, 2, true)), large);
  EXPECT_EQ(changed("c.ppm", 3, "99"), corrupt);
  EXPECT_EQ(changed("gif.gif", 6, number(65000, 2) + number(65000, 2)), large);
  write("bad", std::string("\0\0\2\0\0\0\0\0\0\0\0\0", 12) + number(9000, 2) + number(9000, 2) + "\x18" + '\0' +
                   std::string(300, 'x'));
  EXPECT_EQ(c("imread('bad')"), corrupt);
}

// A negative height means that the first row of the file is the top row.
TEST_F(ImageFiles, BmpFromTheTop) {
  for (const char* image : {"uint8(reshape(0:104, 5, 7, 3))", "uint8(reshape(0:34, 5, 7))"}) {
    c(std::string("x = ") + image + "; imwrite(x, 'x.bmp'); 1");
    std::ifstream in(dir / "x.bmp", std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), {});
    write("top.bmp", s.replace(22, 4, number(uint32_t(-5), 4)));
    expectTrue(
        c, {"isequal(imread('top.bmp'), flip(x, 1))", "q = imfinfo('top.bmp'); isequal([q.Width q.Height], [7 5])"});
  }
}

#else

TEST(Interp, ImagesNotAvailable) {
  Classes c;
  EXPECT_EQ(c("f = [tempname() '.png']; imwrite(1, f)"), "error Eigenkleid:image:notAvailable");
  EXPECT_EQ(c("fclose(fopen(f, 'w')); imshow(f)"), "error Eigenkleid:image:notAvailable");
  EXPECT_EQ(c("delete(f); figure('Visible', 'off'); h = imshow([1 0]); strcmp(h.Type, 'image')"), "logical 1x1 1");
  EXPECT_EQ(c("imread('nofile.png')"), "error Eigenkleid:imread:fileNotFound");
}

#endif

}  // namespace
