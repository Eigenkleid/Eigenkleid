function [y, n] = helper(x, varargin)
% HELPER doubles its input.
y = twice(x);
n = numel(varargin);
end

function y = twice(x)
y = hidden(x) + x;
end
