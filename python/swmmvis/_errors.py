# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Exceptions raised by swmmvis."""


class SwmmvisError(Exception):
    """Base class of swmmvis errors."""


class HostError(SwmmvisError):
    """SWMMVis refused or could not complete a request; the text says why."""


class GuiThreadError(SwmmvisError):
    """A call that needs SWMMVis's GUI thread came from another thread."""


class ReadOnlyError(SwmmvisError):
    """A read lease (``inst.solver(read=True)``) refused a member that changes the model."""


class ToolInputError(SwmmvisError):
    """A tool's ``validate`` refused the values it was given; the text says why."""
