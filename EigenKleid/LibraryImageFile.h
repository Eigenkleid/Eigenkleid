// EigenKleid: imread, imwrite and imfinfo.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryImageFile_H
#define EigenKleid_LibraryImageFile_H

#include "Images.h"
#include "Library.h"
#include <fstream>
#include <iterator>

namespace EigenKleid {
namespace internal {

static constexpr const char imageFiles[] = R"EL(
% The path of a picture file, which can be named without its extension when fmt gives it.
function p = el_impath(file, fmt, name)
  el_check((ischar(file) && isrow(file)) || (isstring(file) && isscalar(file)), name, 'the file name must be text'); el_check((ischar(fmt) && size(fmt, 1) <= 1) || (isstring(fmt) && isscalar(fmt)), name, 'the format must be text');
  file = char(file); p = el_imfile(file); if isempty(p) && ~isempty(fmt), p = el_imfile([file '.' char(fmt)]); end
  if isempty(p), error(['EigenKleid:' name ':fileNotFound'], '%s: the file ''%s'' does not exist', name, file); end
end
function [img, map, alpha] = imread(file, varargin)
  el_check(nargin > 0, 'imread', 'a file name is needed'); a = varargin; fmt = ''; frames = 1; region = {}; options = {'Frames', 'Index', 'PixelRegion'};
  if ~isempty(a) && (ischar(a{1}) || isstring(a{1})) && ~any(strcmpi(char(a{1}), options)), fmt = a{1}; a(1) = []; end
  if ~isempty(a) && isnumeric(a{1}), frames = a{1}; a(1) = []; end
  p = el_impath(file, fmt, 'imread'); el_check(mod(numel(a), 2) == 0, 'imread', 'options must be given as name and value pairs');
  for k = 1:2:numel(a)
    if any(strcmpi(a{k}, options(1:2))), frames = a{k+1}; elseif strcmpi(a{k}, 'PixelRegion'), region = a{k+1}; else, error('EigenKleid:imread:badOption', 'imread: the option ''%s'' is not supported', char(a{k})); end
  end
  if (ischar(frames) || isstring(frames)) && strcmpi(frames, 'all'), frames = []; else, el_check(isnumeric(frames) && isvector(frames) && all(frames >= 1 & frames == fix(frames)), 'imread', 'the number of a frame must be a positive integer'); end
  [img, map, alpha] = el_imdecode(p, double(frames));
  if ~isempty(region)
    el_check(iscell(region) && numel(region) == 2, 'imread', 'the region must be {rows, columns}'); q = cell(1, 2);
    for k = 1:2
      r = double(region{k}); el_check(any(numel(r) == [2 3]), 'imread', 'the rows and columns must be [first last] or [first step last]'); if numel(r) == 2, r = [r(1) 1 r(2)]; end, r(3) = min(r(3), size(img, k)); q{k} = r(1):r(2):r(3);
    end
    img = img(q{:}, :, :); if ~isempty(alpha), alpha = alpha(q{:}, :, :); end
  end
end
function s = imfinfo(file, fmt)
  if nargin < 1, el_check(false, 'imfinfo', 'a file name is needed'); end, if nargin < 2, fmt = ''; end
  p = el_impath(file, fmt, 'imfinfo'); [q, map] = el_iminfo(p); d = dir(p); types = {'grayscale', 'truecolor', 'indexed'};
  s = struct('Filename', fullfile(d(1).folder, d(1).name), 'FileModDate', d(1).date, 'FileSize', d(1).bytes, 'Format', q.Format, 'FormatVersion', '', 'Width', q.Width, 'Height', q.Height, 'BitDepth', q.BitDepth, 'ColorType', types{q.Kind + 1}, 'Colormap', map);
  if q.Frames > 1, s = repmat(s, 1, q.Frames); end
end
% The values of a picture with so many bits, from any class that a picture can have.
function v = el_imvalues(x, bits)
  if isfloat(x), x = min(max(double(x), 0), 1); elseif isa(x, 'uint8'), x = double(x) / 255; elseif isa(x, 'uint16'), x = double(x) / 65535; else, x = double(x); end
  v = round(x * (2 ^ bits - 1)); v(isnan(v)) = 0;
end
function imwrite(img, varargin)
  name = 'imwrite'; el_check(nargin > 1, name, 'an image and a file name are needed'); a = varargin; map = []; indexed = ~(ischar(a{1}) || isstring(a{1}));
  el_check((isfloat(img) || islogical(img) || isa(img, 'uint8') || isa(img, 'uint16')) && isreal(img) && ~issparse(img), name, 'the image must be a full real array of class double, single, logical, uint8 or uint16');
  el_check(~isempty(img) && ndims(img) <= 3 && any(size(img, 3) == [1 3]), name, 'the image must be M-by-N or M-by-N-by-3');
  if indexed
    map = a{1}; a(1) = []; el_check(isnumeric(map) && isreal(map) && ~isempty(map) && ismatrix(map) && size(map, 2) == 3, name, 'the color map must have three columns'); el_check(ismatrix(img), name, 'an indexed image must be a matrix'); map = double(map);
    el_check(all(map(:) >= 0 & map(:) <= 1), name, 'the values of the color map must be from 0 to 1');
  end
  el_check(~isempty(a) && ((ischar(a{1}) && isrow(a{1})) || (isstring(a{1}) && isscalar(a{1}))), name, 'a file name is needed'); file = char(a{1}); a(1) = [];
  if mod(numel(a), 2) == 1, fmt = a{1}; a(1) = []; el_check(ischar(fmt) || isstring(fmt), name, 'the format must be text'); fmt = char(fmt); else, [~, ~, fmt] = fileparts(file); fmt = fmt(2:end); end
  el_check(~isempty(fmt), name, 'the format is needed, as an argument or as the extension of the file name'); fmt = lower(fmt); if any(strcmp(fmt, {'jpeg', 'jpe'})), fmt = 'jpg'; end
  if ~any(strcmp(fmt, {'png', 'jpg', 'bmp', 'pgm', 'ppm', 'pnm'})), error('EigenKleid:imwrite:badFormat', 'imwrite: the format ''%s'' is not supported', fmt); end
  quality = 75; alpha = []; trns = []; bits = 8; png = strcmp(fmt, 'png'); if islogical(img), bits = 1; elseif isa(img, 'uint16') && png && ~indexed, bits = 16; end
  for k = 1:2:numel(a)
    el_check(ischar(a{k}) || isstring(a{k}), name, 'the name of an option must be text'); v = a{k+1};
    switch lower(char(a{k}))
      case 'quality', el_check(isnumeric(v) && isscalar(v) && v >= 0 && v <= 100, name, 'the quality must be from 0 to 100'); quality = double(v);
      case 'alpha', el_check(png && ~indexed, name, 'only PNG files of images without a color map can have the option Alpha'); el_check((isnumeric(v) || islogical(v)) && isequal(size(v), [size(img, 1) size(img, 2)]), name, 'the size of alpha must be that of the image'); alpha = v;
      case 'transparency', el_check(png && indexed && isnumeric(v) && numel(v) <= size(map, 1), name, 'only PNG files of images with a color map can have the option Transparency, with one value for each color'); trns = el_imvalues(double(v(:)), 8);
      case 'bitdepth', el_check(isnumeric(v) && isscalar(v) && any(v == [1 8 16]) && (v < 16 || (png && ~indexed)) && ~(v == 1 && size(img, 3) == 3), name, 'this bit depth is not supported'); bits = double(v);
      otherwise, warning('EigenKleid:imwrite:ignoredOption', 'imwrite: the option ''%s'' has no effect', char(a{k}));
    end
  end
  if indexed
    x = double(img); if isfloat(img), x = x - 1; end, el_check(all(x(:) >= 0 & x(:) == fix(x(:))), name, 'the values of an indexed image must be numbers of colors'); top = max(x(:)) + 1;
    if top > size(map, 1), warning('EigenKleid:imwrite:smallMap', 'imwrite: the color map has too few colors; black is used for the others'); map(top, 3) = 0; end
    if any(strcmp(fmt, {'png', 'bmp'})), el_check(size(map, 1) <= 256, name, 'the color map can have at most 256 colors'); if size(map, 1) > 2, bits = 8; end
    else, img = reshape(map(x(:) + 1, :), [size(x) 3]); indexed = false; bits = 8; end
  end
  if ~indexed
    if ~any(strcmp(fmt, {'png', 'bmp'})), bits = 8; end, if size(img, 3) == 3, bits = max(bits, 8); end
    if ~isempty(alpha), bits = max(bits, 8); alpha = el_imvalues(alpha, bits); end
    el_check(~strcmp(fmt, 'pgm') || size(img, 3) == 1, name, 'a PGM file cannot have colors'); if strcmp(fmt, 'ppm') && size(img, 3) == 1, img = repmat(img, 1, 1, 3); end, x = el_imvalues(img, bits); map = [];
  end
  el_imencode(file, fmt, x, round(map * 255), alpha, trns, bits, quality);
end
)EL";

template <typename Config>
struct ImageFileLib {
  using L = Lib<Config>;
  using Values = std::vector<Array>;

  static images::Picture read(const Array& path, bool headerOnly) {
    files::ifstream f(path.text(), std::ios::binary);
    if (!f) raise("The file '" + path.text() + "' cannot be opened", "EigenKleid:image:cannotOpen");
    return images::decode(std::string(std::istreambuf_iterator<char>(f), {}), headerOnly);
  }
  static Array mapOf(const images::Picture& p) {
    const size_t n = p.map.size();
    std::vector<double> v(3 * n);
    for (size_t k = 0; k < n; ++k)
      for (size_t c = 0; c < 3; ++c) v[c * n + k] = p.map[k][c] / 255.0;
    return Array::make(ClassId::Double, {Eigen::Index(n), n ? 3 : 0}, std::move(v));
  }
  // An array of rows x columns x channels x frames, from the values of all frames row by row.
  template <typename T>
  static Array arrayOf(ClassId id, const images::Picture& p, const std::vector<uint16_t>& from, size_t channels,
                       const std::vector<size_t>& frames) {
    const size_t h = p.height, w = p.width, n = h * w * channels;
    std::vector<T> v(n * frames.size());
    for (size_t f = 0; f < frames.size(); ++f)
      for (size_t j = 0; j < h; ++j)
        for (size_t i = 0; i < w; ++i)
          for (size_t c = 0; c < channels; ++c)
            v[f * n + (c * w + i) * h + j] = T(from[frames[f] * n + (j * w + i) * channels + c]);
    return Array::make(id, {Eigen::Index(h), Eigen::Index(w), Eigen::Index(channels), Eigen::Index(frames.size())},
                       std::move(v));
  }
  static Array imageOf(const images::Picture& p, int bits, const std::vector<uint16_t>& from, size_t channels,
                       const std::vector<size_t>& frames) {
    if (bits == 16) return arrayOf<uint16_t>(ClassId::UInt16, p, from, channels, frames);
    return arrayOf<uint8_t>(bits == 1 ? ClassId::Logical : ClassId::UInt8, p, from, channels, frames);
  }
  static Values decode(const Values& a) {
    const images::Picture p = read(a.at(0), false);
    std::vector<size_t> frames;
    for (double k : a.at(1).template convertedTo<double>()) {
      if (!(k >= 1 && k <= double(p.frames)))
        raise("imread: the file has " + std::to_string(p.frames) + " frames", "EigenKleid:imread:badFrame");
      frames.push_back(size_t(k) - 1);
    }
    if (a[1].isEmpty())
      for (size_t k = 0; k < p.frames; ++k) frames.push_back(k);
    return {imageOf(p, p.bits, p.samples, size_t(p.channels), frames), mapOf(p),
            p.alpha.empty() ? Array() : imageOf(p, p.alphaBits, p.alpha, 1, frames)};
  }
  static Values info(const Values& a) {
    const images::Picture p = read(a.at(0), true);
    Array s = Array::structArray({1, 1}, {"Format", "Width", "Height", "BitDepth", "Kind", "Frames"});
    s.mutableStruct().values = {Array::chars(p.format),
                                Array::scalar(double(p.width)),
                                Array::scalar(double(p.height)),
                                Array::scalar(double(p.fileBits)),
                                Array::scalar(p.indexed         ? 2.0
                                              : p.channels == 3 ? 1.0
                                                                : 0.0),
                                Array::scalar(double(p.frames))};
    return {s, mapOf(p)};
  }
  // el_imencode(file, format, values, map, alpha, transparency, bits, quality)
  static void encode(const Values& a) {
    images::Picture p;
    p.format = a.at(1).text();
    p.height = size_t(a.at(2).dim(0));
    p.width = size_t(a[2].dim(1));
    p.channels = int(a[2].dim(2));
    p.bits = L::toInt(a.at(6));
    p.indexed = !a.at(3).isEmpty();
    const auto rows = [&](const Array& x, size_t channels) {
      const std::vector<double> v = x.template convertedTo<double>();
      std::vector<uint16_t> r;
      r.reserve(v.size());
      for (size_t j = 0; j < p.height; ++j)
        for (size_t i = 0; i < p.width; ++i)
          for (size_t c = 0; c < channels; ++c) r.push_back(uint16_t(v[(c * p.width + i) * p.height + j]));
      return r;
    };
    p.samples = rows(a[2], size_t(p.channels));
    if (!a.at(4).isEmpty()) p.alpha = rows(a[4], 1);
    const std::vector<double> map = a[3].template convertedTo<double>();
    const size_t n = map.size() / 3;
    for (size_t k = 0; k < n; ++k) p.map.push_back({uint8_t(map[k]), uint8_t(map[n + k]), uint8_t(map[2 * n + k])});
    for (double v : a.at(5).template convertedTo<double>()) p.mapAlpha.push_back(uint8_t(v));
    const std::string bytes = images::encode(p, L::toInt(a.at(7)));
    files::ofstream f(a[0].text(), std::ios::binary);
    f.write(bytes.data(), std::streamsize(bytes.size()));
    f.close();
    if (!f) raise("imwrite: the file '" + a[0].text() + "' cannot be written", "EigenKleid:imwrite:cannotWrite");
  }
};

template <typename Config>
void Lib<Config>::registerImageFile(In& in) {
  using A = ImageFileLib<Config>;
  in.addFunction("el_imfile", [](In& in, Values& a, int) { return one(Array::chars(in.findFile(a.at(0).text()))); });
  in.addFunction("el_imdecode", [](In&, Values& a, int) { return A::decode(a); });
  in.addFunction("el_iminfo", [](In&, Values& a, int) { return A::info(a); });
  in.addFunction("el_imencode", [](In&, Values& a, int) -> Values {
    A::encode(a);
    return {};
  });
  if constexpr (Config::indexBase == 1) in.addScriptFunctions(imageFiles);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryImageFile_H
