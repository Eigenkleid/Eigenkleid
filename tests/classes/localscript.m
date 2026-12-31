% A script file with a local function.
lq = helper(3);
lh = @(x) helper(x) + 1;
function r = helper(x)
  r = 2 * x;
end
