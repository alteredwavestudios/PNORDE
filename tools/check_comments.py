# ============================================================================
# check_comments.py - which parts of the source code have no explanation?
# ============================================================================
# WHAT IT DOES
#   Looks at every file in Source/ and says
#     1. which file does not begin with an explanation (WHAT IT DOES or WHAT IT SHOWS, WHO USES IT)
#     2. which longer function (12 lines and more) has no comment above it or in its first lines
# HOW TO USE IT
#   python tools/check_comments.py         0 = everything is explained, 1 = something is missing
# BE CAREFUL
#   It only sees whether there is a comment, not whether it is a good one. The rules are in CONTRIBUTING.md.
# ============================================================================
import glob, io, os, re, sys

source = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Source')
longest_without = 12
# Functions of JUCE that every window has. Their names say it all.
known = {'paint', 'paintButton', 'paintOverChildren', 'resized', 'mouseDown', 'mouseUp', 'mouseDrag', 'mouseMove', 'mouseEnter', 'mouseExit', 'mouseDoubleClick', 'mouseWheelMove',
         'keyPressed', 'timerCallback', 'getTooltip', 'visibilityChanged'}
files = functions = 0
missing = []
for path in sorted(glob.glob(os.path.join(source, '*'))):
    name = os.path.basename(path)
    lines = io.open(path, encoding='utf-8-sig').read().split('\n')
    files += 1
    top = '\n'.join(line for line in lines[:90] if line.startswith('//'))
    if not re.search(r'^// WHAT (IT DOES|IT SHOWS|IT IS|YOU SEE)', top, re.M) or not re.search('WHO USES IT|WHERE TO LOOK|[Ii]ncluded|Part of the class|Used by|used by', top):
        missing.append(f'{name}: no explanation at the top')
    # A function: a line that ends with ")" or ") const" and so on, and a "{" on the next line at the same distance from the edge.
    for i in range(1, len(lines) - 1):
        if lines[i].strip() != '{' or '[' in lines[i - 1]: continue             # ("[": a function inside a call)
        head = i - 1
        while head > 0 and i - head < 8 and (not re.match(r'^ {0,4}[A-Za-z_~]', lines[head]) or lines[head - 1].rstrip().endswith((',', '('))): head -= 1
        first = lines[head]
        if not re.match(r'^ {0,4}(?! |if\b|for\b|while\b|switch\b|else\b|do\b|return\b|struct\b|class\b|enum\b|namespace\b|union\b|const auto\b|auto\b)[\w:<>,&\*~ ]+\(', first): continue
        if ';' in ' '.join(line.split('//')[0] for line in lines[head:i]): continue             # a call, not a function
        function = re.search(r'([\w~]*)[^\w(]*\(', first).group(1)
        if function in known: continue
        indent = len(lines[i]) - len(lines[i].lstrip())
        end = i + 1
        while end < len(lines) and not (lines[end].startswith(' ' * indent + '}') and len(lines[end]) - len(lines[end].lstrip()) == indent): end += 1
        functions += 1
        if end - i < longest_without: continue
        above = head - 1
        while above > 0 and lines[above].strip().startswith('template'): above -= 1
        said = lines[above].strip().startswith('//') or any('//' in line for line in lines[head:i + 5])
        if not said: missing.append(f'{name}:{head + 1}: {first.strip()[:110]}   ({end - i} lines)')
for line in missing: print(line)
print(f'{files} files, {functions} functions, {len(missing)} without an explanation')
sys.exit(1 if missing else 0)
