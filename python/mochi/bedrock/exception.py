# (C) 2026 The University of Chicago
# See COPYRIGHT in top-level directory.

"""
Exception class for all the errors that the Bedrock C++ layer reports.

The pybedrock_server and pybedrock_client modules both translate
bedrock::Exception into this class. Thus the Python type of an error
does not depend on the order in which these modules were imported.
"""


class BedrockException(RuntimeError):
    pass
