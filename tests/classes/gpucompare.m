% Compares each gpuArray operation on values of a class with the result of the CPU; returns the number of cases and a list of differences.
function [c, bad] = gpucompare(name)
  p = str2func(name); o = @double; if strcmp(name, 'double'), o = @single; end
  bad = ''; rng(1); a = p(randn(7, 5)); b = p(randn(7, 5)); z = complex(a, b); w = complex(b, 2*a); r = p(rand(7,5)); v = p(randn(1000,1)); t = p(randn(3,300,4)); n = a; n(3) = NaN; n(5) = Inf; n(6) = -Inf; k = p(randi([-3 3],7,5));
  f2 = {@plus,@minus,@times,@rdivide,@ldivide,@eq,@ne};
  for i = 1:numel(f2), cmp(f2{i},{a,b}); cmp(f2{i},{z,w}); cmp(f2{i},{a,w}); cmp(f2{i},{z,b}); cmp(f2{i},{a,b(1,:)}); cmp(f2{i},{a(:,1),z(1,:)}); cmp(f2{i},{t,t(:,1,:)}); cmp(f2{i},{a,2}); cmp(f2{i},{0.1,a}); cmp(f2{i},{n,a}); cmp(f2{i},{o(a),b}); cmp(f2{i},{z,1i}); end
  f3 = {@lt,@le,@gt,@ge,@max,@min,@atan2,@hypot}; for i = 1:numel(f3), cmp(f3{i},{a,b}); cmp(f3{i},{k,0}); cmp(f3{i},{n,0.1}); cmp(f3{i},{n,n.'*0+1}); cmp(f3{i},{a,b(1,:)}); cmp(f3{i},{0.3,a}); end
  tv = p([0.1 0.2 0.3 0.7]); for i = 1:4, for d = [0.1 0.2 0.3 0.7], cmp(f3{i},{tv,d}); cmp(f3{i},{d,tv}); cmp(@eq,{tv,d}); cmp(@ne,{d,tv}); end, end
  cmp(@power,{r,a}); cmp(@power,{a,2}); cmp(@power,{a,3}); cmp(@power,{a,0.5}); cmp(@power,{k,k}); cmp(@power,{z,2}); cmp(@power,{z,3}); cmp(@power,{2,a}); cmp(@power,{a,1}); cmp(@power,{a,-1});
  u = {@uminus,@conj,@real,@imag,@abs,@angle,@exp,@isnan,@isinf,@isfinite,@transpose,@ctranspose,@log,@sqrt,@sin,@cos}; for i = 1:numel(u), cmp(u{i},{a}); cmp(u{i},{z}); cmp(u{i},{n}); cmp(u{i},{r}); end
  u = {@log2,@log10,@tan,@sinh,@cosh,@tanh,@asin,@acos,@atan,@asinh,@acosh,@atanh,@floor,@ceil,@fix,@round,@sign,@cumsum,@sort,@inv}; for i = 1:numel(u), x = r; if i == 20, x = a(1:5,:); end, cmp(u{i},{x}); if i ~= 20, cmp(u{i},{a}); cmp(u{i},{n}); cmp(u{i},{k+0.5}); end, end
  q = {@sum,@prod,@mean,@any,@all}; for i = 1:numel(q), for x = {a,z,v,t,n,k,r(1,:),z(3,3)}, cmp(q{i},x); cmp(q{i},{x{1},1}); cmp(q{i},{x{1},2}); cmp(q{i},{x{1},3}); cmp(q{i},{x{1},'all'}); end, end
  q = {@max,@min}; for i = 1:2, for x = {a,v,t,n,k}, cmp(q{i},x); cmp(q{i},{x{1},[],1}); cmp(q{i},{x{1},[],2}); cmp(q{i},{x{1},[],3}); cmp(q{i},{x{1},[],'all'}); end, end
  cmp(@mtimes,{a,b.'}); cmp(@mtimes,{z,w.'}); cmp(@mtimes,{a,w.'}); cmp(@mtimes,{z,b.'}); cmp(@mtimes,{v,v'}); cmp(@mtimes,{v',v}); cmp(@mtimes,{a,o(b.')}); cmp(@mtimes,{a,2}); cmp(@mtimes,{a>0,b.'}); cmp(@mtimes,{p(randn(200,150)),p(randn(150,310))}); cmp(@mrdivide,{a,3}); cmp(@mldivide,{a(1:5,:),b(1:5,1)});
  for m = [1 2 3 7 8 60 100 128 1009 4096], x = p(randn(m,3)); cmp(@fft,{x}); cmp(@ifft,{complex(x,2*x)}); cmp(@fft,{x.',[],2}); end, cmp(@fft,{t,[],2}); cmp(@ifft,{t,300,2}); cmp(@fft,{a,16}); cmp(@fft2,{z});
  cmp(@permute,{t,[3 1 2]}); cmp(@permute,{t,[2 1 3]}); cmp(@reshape,{t,[],12}); cmp(@reshape,{t,[4 900]}); cmp(@reshape,{z,5,7}); cmp(@complex,{a,b}); cmp(@complex,{a,2}); cmp(@complex,{a}); cmp(@not,{a>0}); cmp(@and,{a>0,b>0}); cmp(@or,{a>0,b>0}); cmp(@sum,{a>0}); cmp(@any,{a>0,2}); cmp(@single,{a>0}); cmp(@single,{z}); cmp(@single,{a}); cmp(@double,{a}); cmp(@double,{z}); cmp(@norm,{a}); cmp(@size,{a}); cmp(@repmat,{a,2,3}); cmp(@numel,{t}); cmp(@max,{int8([1 2 3])}); cmp(@plus,{int8([1 2 3]),1}); cmp(@plus,{1:3,2});
  for x = {a,z,n,n>0,k,v}, cmp(@nnz,x); cmp(@allfinite,x); end
  S = sprandn(7, 5, 0.4); C = S + 1i*sprandn(7, 5, 0.4); C(2, :) = 0; o = p(randn(5, 3)); q = complex(o, 2*o); e = sparse(7, 5); l = sparse(1, 1000, 2);
  for s = {S,C,e,S>0,S(3,:),C(:,2).'}
    for x = {o,q,o(:,1),q(:,1),sparse(double(o)),n(1:5,:),ones(5,0)}, cmp(@mtimes,{s{1},x{1}}); cmp(@mtimes,{x{1}.',s{1}.'}); cmp(@mtimes,{s{1},x{1}}); cmp(@mtimes,{x{1}',s{1}'}); end
    for x = {S.',C.',e.',sprandn(5,6,0.5)>0}, cmp(@mtimes,{s{1},x{1}}); cmp(@mtimes,{s{1},x{1}}); end, for x = {2,-1i,0,Inf,NaN,true}, cmp(@times,{s{1},x{1}}); cmp(@mtimes,{x{1},s{1}}); cmp(@rdivide,{s{1},x{1}}); end
    for x = {S,C,e,-s{1}}, cmp(@plus,{s{1}*1,x{1}}); cmp(@minus,{s{1}*1,x{1}}); end, cmp(@norm,{s{1},1}); cmp(@sum,{s{1},1}); cmp(@sum,{s{1},2}); cmp(@allfinite,s);
    for f = {@(x) (2*x).',@(x) (2*x)',@(x) full(2*x),@(x) sum(2*x),@(x) sum(2*x,2),@(x) norm(2*x,1),@(x) norm(2*x,Inf),@(x) norm(2*x,'inf'),@(x) allfinite(2*x),@(x) 2*x+x,@(x) 2*x-x/3,@(x) (2*x)*(2*x)'}, cmp(f{1},s); end
    for f = {@uminus,@conj,@real,@imag,@abs,@round,@floor,@ceil,@fix,@sign,@full,@double,@find,@isreal,@nonzeros,@sum}, cmp(f{1},s); end
    cmp(@ctranspose,s); cmp(@transpose,s); cmp(@nnz,s); cmp(@allfinite,s); cmp(@mtimes,{s{1},2}); cmp(@mtimes,{s{1},a}); cmp(@norm,{s{1},inf});
  end, cmp(@mtimes,{l,v}); cmp(@mtimes,{v,l}); cmp(@mtimes,{l',v'}); cmp(@mtimes,{sprandn(400,300,0.02),p(randn(300,40))});
  S = sprandn(300,200,0.05); C = S+1i*sprandn(300,200,0.05); cmp(@mtimes,{S',S}); cmp(@mtimes,{C,C'}); cmp(@mtimes,{S',C}); cmp(@round,{C}); D = sparse(randn(300)); cmp(@mtimes,{D,D}); cmp(@mtimes,{D,1i*D}); for f = {@floor,@ceil,@fix,@round}, cmp(f{1},{z}); cmp(f{1},{complex(n,a)}); end
  A = p(randn(6) + 5*eye(6)); C = A + 2i*p(eye(6)); X = {p(randn(6,3)),p(randn(6,1)+1i),(1:6)' > 2,(1:6)',single((1:6)')}; for s = {A,C}
    for x = X, cmp(@mldivide,{s{1},x{1}}); cmp(@mldivide,{s{1},x{1}}); cmp(@mrdivide,{x{1}.',s{1}}); cmp(@mrdivide,{x{1}.',s{1}}); end, cmp(@mldivide,{s{1},ones(5,1)}); cmp(@mldivide,{s{1},ones(6,0)}); cmp(@mldivide,{s{1},sparse(eye(6))}); cmp(@mrdivide,{ones(1,5),s{1}});
  end, S = sprandn(6,6,0.4); for x = {S,1i*S,sparse(6,6)}, cmp(@plus,{randn(6),x{1}}); cmp(@minus,{x{1},randn(6)}); end
  big = p(randn(1, 3e5)); cmp(@nnz,{big}); cmp(@nnz,{big>1}); cmp(@max,{big}); cmp(@min,{big}); if canUseGPU && abs(double(gather(sum(gpuArray(big)))) - sum(double(big))) > 1e-4, bad = 'sum of a long vector'; end
  [c, m] = cmp(); if ~isempty(m), bad = m; end
end
function [c, bad] = cmp(f, args)
  persistent n m; if isempty(n), n = 0; m = ''; end, if nargin == 0, c = n; bad = m; n = 0; m = ''; return; end
  n = n + 1; e = ''; h = []; g = []; E = '';
  try, h = f(args{:}); catch q, e = q.message; end
  ga = args; ga{1} = gpuArray(ga{1}); if numel(ga) > 1 && ~ischar(ga{2}) && ~isempty(ga{2}) && mod(n, 2) && ~any(strcmp(func2str(f), {'sum','prod','mean','any','all','fft','ifft','permute','reshape','repmat','max','min'})), ga{2} = gpuArray(ga{2}); end
  try, g = f(ga{:}); g0 = g; g = gather(g); catch q, E = q.message; end
  ok = strcmp(e, E); t = '';
  if ok && isempty(e)
    tol = 2e-6; if isa(h, 'double') && isa(g, 'double'), tol = 4e-15; end
    szp = size(h); szq = size(g); p = double(h(:)); q = double(g(:)); same = isequal(szp, szq) && strcmp(class(h), class(g)); 
    if same, l = isfinite(p); lq = isfinite(q); d = abs(p(l & lq) - q(l & lq)); s = max([abs(p(l)); 1e-6]); ok = isequal(l, lq) && (all(d(:) <= tol * max(s, 1))) && isequaln(real(p(~l & ~isnan(p))), real(q(~l & ~isnan(p)))); t = sprintf('%g rel', max([d(:); 0]) / s); else, ok = false; t = [class(h) ' ' class(g) ' ' mat2str(size(h)) ' ' mat2str(size(g))]; end
  end
  if ~ok, c = cellfun(@(x) [class(x) mat2str(size(x)) char('r' - 15 * ~isreal(x))], args, 'UniformOutput', false); m = [m sprintf('%s(%s): %s | %s | %s\n', func2str(f), strjoin(c, ','), t, e, E)]; end
end
