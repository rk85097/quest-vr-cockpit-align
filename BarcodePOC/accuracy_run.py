"""Shared environment for short-lived USB helper processes."""
import os
from measure_pose import root

env=dict(os.environ,TEMP=str(root/'tmp'),TMP=str(root/'tmp'),ADB_MDNS_AUTO_CONNECT='0',ADB_MDNS='0')
