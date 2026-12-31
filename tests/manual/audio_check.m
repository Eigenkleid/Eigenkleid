% Manual check of the real audio device: eigenkleid tests/manual/audio_check.m
% It plays a quiet tone and records one second. The first time, macOS asks for the microphone permission and waits.
d = audiodevinfo;
for k = 1:numel(d.output), fprintf('output %d: %s (%s)\n', d.output(k).ID, d.output(k).Name, d.output(k).DriverVersion); end
for k = 1:numel(d.input), fprintf('input %d: %s (%s)\n', d.input(k).ID, d.input(k).Name, d.input(k).DriverVersion); end

fs = 44100;
t = (0:fs / 2 - 1)' / fs;
y = 0.03 * sin(2 * pi * 440 * t) .* min(1, 20 * min(t, 0.5 - t));
p = audioplayer([y y], fs);
p.StartFcn = @(~, ~) fprintf('StartFcn\n');
p.StopFcn = @(~, ~) fprintf('StopFcn\n');
tic; playblocking(p); fprintf('playblocking of 0.5 s took %.3f s\n', toc);

play(p); pause(0.2); pause(p);
fprintf('paused at sample %d of %d\n', p.CurrentSample, p.TotalSamples);
tic; resume(p); while isplaying(p), pause(0.01); end, fprintf('the rest took %.3f s\n', toc);

tic; sound(y, fs); sound(y / 2, 22050); fprintf('two calls of sound took %.3f s\n', toc);
pause(0.3); clear sound

r = audiorecorder(fs, 16, 1);
tic; recordblocking(r, 1); fprintf('recordblocking of 1 s took %.3f s\n', toc);
x = getaudiodata(r);
fprintf('%d samples, largest value %.5f, rms %.5f\n', numel(x), max(abs(x)), sqrt(mean(x.^2)));
if ~any(x), disp('Only zeros: the program probably has no permission to use the microphone.'); end
