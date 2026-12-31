function varargout = subsref(obj, s), varargout = {nargout, s(1).type, 'more'}; varargout(max(nargout, 1)+1:end) = []; end
