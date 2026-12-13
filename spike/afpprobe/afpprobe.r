#include "Types.r"
#include "Processes.r"
/* One alert: the verdict, in ^0.  No MultiFinder, no SIZE resource needed. */
resource 'DITL' (128) {
	{
		{100, 330, 120, 390}, Button { enabled, "OK" };
		{ 10,  70,  90, 390}, StaticText { disabled, "^0" };
	}
};
resource 'ALRT' (128) {
	{60, 40, 190, 450}, 128,
	{ OK, visible, silent, OK, visible, silent,
	  OK, visible, silent, OK, visible, silent },
	centerMainScreen
};
