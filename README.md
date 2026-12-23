[нормальн окрестики нолики.cpp](https://github.com/user-attachments/files/36747225/default.cpp)
#include <iostream>

char board[3][3];
char player = 'X';

void initboard() 
{
	printf("\n");
	for (int r = 0; r < 3; r++) {
		printf("%c | %c | %c \n", board[r][0], board[r][1], board[r][2]);
		if (r < 2) printf("---+---+---\n");
	}
	printf("\n");
	return 0;
}

void chek_win() 
{
	for (int i = 0; i < 3; i++) {
		if (board[i][0] == player && board[i][1] == player && board[i][2] == player) return 1;
		if (board[0][i] == player && board[1][i] == player && board[2][i] == player) return 1;
	}
	if (board[0][0] == player && board[1][1] == player && board[2][2] == player) return 1;
	if (board[0][2] == player && board[1][1] == player && board[2][0] == player) return 1;
	return 0;
}

int main()
{
   






}

