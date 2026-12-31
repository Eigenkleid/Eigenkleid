function interp_golden(corpusPath, outPath)
  % Writes golden results for the interpreter corpus, in the format of tests/InterpCorpus.h.
  fin = fopen(corpusPath, 'r');
  fout = fopen(outPath, 'w');
  lineno = 0;
  while true
    line = fgetl(fin);
    if ~ischar(line), break; end
    lineno = lineno + 1;
    if isempty(line) || line(1) == '#', continue; end
    [pre, tail] = split_line(line);
    fprintf(fout, 'L%d %s\n', lineno, run_one(pre, tail));
  end
  fclose(fin);
  fclose(fout);
end

function out = run_one(pre__, tail__)
  try
    if ~isempty(pre__)
      out__ = evalc([pre__ ';']);
    end
    v__ = eval(tail__);
    out = repr(v__);
  catch e__
    out = error_kind(e__);
  end
end

% The kinds of errors of errorKind in tests/InterpCorpus.h.
function s = error_kind(e)
  s = 'error';
  if strcmp(e.identifier, 'Octave:undefined-function')
    s = 'error undefined';
  elseif strcmp(e.identifier, 'Octave:parse-error') || strncmp(e.message, 'parse error', 11)
    s = 'error parse';
  elseif ~isempty(regexp(e.message, 'too many output', 'once'))
    s = 'error outputs';
  end
end

% Splits at the last ';' outside brackets and quotes.
function [pre, tail] = split_line(line)
  depth = 0; inq = false; last = 0; prev = ' '; k = 1;
  while k <= numel(line)
    c = line(k);
    if inq
      if c == ''''
        if k < numel(line) && line(k + 1) == ''''
          k = k + 1;
        else
          inq = false;
        end
      end
    elseif c == ''''
      if ~(isletter(prev) || any(prev == '0123456789_)]}''.'))
        inq = true;
      end
    elseif any(c == '([{')
      depth = depth + 1;
    elseif any(c == ')]}')
      depth = depth - 1;
    elseif c == ';' && depth == 0
      last = k;
    end
    if c ~= ' ', prev = c; end
    k = k + 1;
  end
  pre = strtrim(line(1:last - 1));
  tail = strtrim(line(last + 1:end));
end

function s = dimstr(d)
  s = sprintf('%dx', d);
  s = s(1:end - 1);
end

function s = repr(v)
  if iscell(v)
    parts = cell(1, numel(v));
    for k = 1:numel(v), parts{k} = repr(v{k}); end
    s = sprintf('cell %s {%s}', dimstr(size(v)), strjoin(parts, ' ; '));
  elseif isstruct(v)
    f = fieldnames(v)';
    parts = {};
    for k = 1:numel(v)
      for j = 1:numel(f)
        parts{end + 1} = repr(v(k).(f{j}));
      end
    end
    s = sprintf('struct %s %s {%s}', dimstr(size(v)), strjoin(f, ','), strjoin(parts, ' ; '));
  elseif isa(v, 'function_handle')
    s = 'function_handle';
  else
    c = class(v);
    if issparse(v), c = ['sparse ' c]; end
    if iscomplex(v)
      c = [c 'c'];
      % The parts are taken first, because v(:) drops an imaginary part that is zero.
      if issparse(v), v = full(v); end
      re = double(real(v)); im = double(imag(v));
      vals = sprintf(' %.17g,%.17g', [re(:)'; im(:)']);
      if isempty(re), vals = ''; end
    elseif isa(v, 'int64') || isa(v, 'uint64')
      if isa(v, 'int64'), vals = sprintf(' %d', v); else, vals = sprintf(' %u', v); end
      if isempty(v), vals = ''; end
    else
      x = full(double(v(:)));
      vals = sprintf(' %.17g', x);
      if isempty(x), vals = ''; end
    end
    s = sprintf('%s %s%s', c, dimstr(size(v)), vals);
  end
end
