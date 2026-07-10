#!/Users/dulani/Downloads/ot-nRF5340-1-ot-imu/west/bin/python3
# -*- coding: utf-8 -*-
import re
import sys
from clang_format.clang_format_diff import main
if __name__ == '__main__':
    sys.argv[0] = re.sub(r'(-script\.pyw|\.exe)?$', '', sys.argv[0])
    sys.exit(main())
